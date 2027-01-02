#include "Havok.h"

#include "WorldRay.h"
#include "WeaveBody.h"
#include "ChainNative.h"
#include "Util/Detour.h"
#include <Windows.h>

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

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "ChainNative.inl"
namespace ARC::Havok
{
	namespace
	{
		using SetLinVelFn = void (*)(void*, std::uint32_t, const float*, int);

		// 1.16.244. ID 160855 takes the secondary interface, not the world.
		// Bind the BS wrapper which owns locking, queueing and the +0x18 adjustment.
		constexpr std::uint8_t kVelPrologue[] = {
			0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x6C,0x24,0x10,
			0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xEC,0x40
		};
		constexpr std::uint8_t kVelDispatch[] = {
			0x48,0x8D,0x4E,0x18,0x45,0x33,0xC9,0x4C,0x8B,0xC5,
			0x8B,0xD7,0xE8,0x4D,0x54,0xD2,0x00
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

		std::uint32_t ResolveBody(const void* collision, void* world)
		{
			__try {
				return WeaveBody::Resolve(collision, world);
			} __except (1) {
				return kInvalidBodyId;
			}
		}

		[[nodiscard]] std::uint32_t BodyIdFromNode(RE::NiAVObject* a_node, int a_depth, void* world, std::uint32_t wanted)
		{
			if (!a_node || a_depth > 8) {
				return kInvalidBodyId;
			}
			if (IsNpCollision(a_node->collisionObject.get())) {
				auto* np = reinterpret_cast<RE::bhkNPCollisionObject*>(a_node->collisionObject.get());
				const auto id = ResolveBody(np, world);
				if (id != kInvalidBodyId && (wanted == kInvalidBodyId || (id & 0xffffffu) == wanted)) {
					return id;
				}
			}
			if (auto* node = a_node->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					const auto id = BodyIdFromNode(child.get(), a_depth + 1, world, wanted);
					if (id != kInvalidBodyId) {
						return id;
					}
				}
			}
			return kInvalidBodyId;
		}

		[[nodiscard]] std::uintptr_t ResolveLinVel()
		{
			if (!SFCF::Sig::AddressLibraryPresent()) return 0;
			const auto addr = REL::ID(125074).address();
			if (!addr || !SFCF::Sig::BytesMatch(addr, kVelPrologue, "Havok") ||
				!SFCF::Sig::BytesMatch(addr + 0x42, kVelDispatch, "Havok")) return 0;
			return addr;
		}

		std::uint32_t FindBody(RE::TESObjectREFR* a_ref, void* world, std::uint32_t wanted)
		{
			if (!a_ref || !world || !WorldRay::Ready()) {
				return kInvalidBodyId;
			}
			const auto  lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			if (!data || !data->data3D) {
				return kInvalidBodyId;
			}
			return BodyIdFromNode(data->data3D.get(), 0, world, wanted);
		}

		bool DispatchVelocity(void*,std::uint32_t,const RE::NiPoint3&);
        bool ApplyLinearVelocity(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_velocity)
		{
			if (!g_setLinVel || !a_ref) {
				return false;
			}
			auto*            world = NPWorldOf(a_ref);
			const auto       id = FindBody(a_ref, world, kInvalidBodyId);
			if (!world || (id & 0xFFFFFFu) == 0xFFFFFFu) {
				return false;
			}
            return DispatchVelocity(world,id,a_velocity);
        }

        bool DispatchVelocity(void* world, std::uint32_t id, const RE::NiPoint3& a_velocity)
        {
            if (!world || !g_setLinVel || id == kInvalidBodyId) return false;
            // CommonLib lists the three tables out of object-offset order.
			// Reject base worlds and unexpected subobjects before native dispatch.
			const auto* tables = static_cast<const std::uintptr_t*>(world);
			if (tables[0] != RE::VTABLE::hknpBSWorld[1].address() ||
				tables[3] != RE::VTABLE::hknpBSWorld[2].address() ||
				tables[4] != RE::VTABLE::hknpBSWorld[0].address() ||
				!std::isfinite(a_velocity.Dot(a_velocity))) return false;
			alignas(16) float vel[4] = { a_velocity.x, a_velocity.y, a_velocity.z, 0.0f };
			g_setLinVel(world, id, vel, 1);
			return true;
		}
	}

    // Body array offsets shared with WorldRay::ReadBodies. Never retain a
    // pointer across frames or dispatch using a masked (generation-free) ID.
    bool LinkPosition(void* world, RE::NiAVObject* node, std::uint32_t& id, RE::NiPoint3& position)
    {
        if (!world || !node || !g_setLinVel || !IsNpCollision(node->collisionObject.get())) return false;
        __try {
            const auto* collision=node->collisionObject.get();
            id=WeaveBody::Resolve(collision,world);
            if(id==kInvalidBodyId) return false;
            const auto* array=WeaveBody::Field<const unsigned char*>(world,0x38);
            const auto* body=array+size_t(id&0xffffffu)*0xb0u;
            if(!(WeaveBody::Field<unsigned>(body,0x54)&2u)) return false;
            position.x=WeaveBody::Field<float>(body,0x30);
            position.y=WeaveBody::Field<float>(body,0x34);
            position.z=WeaveBody::Field<float>(body,0x38);
            return std::isfinite(position.Dot(position)) && WeaveBody::Resolve(collision,world)==id;
        } __except(1) { return false; }
    }

    bool ContactFrame(void* world, std::uint32_t slot, std::uint32_t& id, RE::NiPoint3& pos, RE::NiPoint3* axes, bool fixedOnly)
    {
        if (!world || !axes || slot >= 0xffffffu) return false;
        __try {
            using WeaveBody::Field;
            const auto* bodies=Field<const unsigned char*>(world,0x38);
            if (!bodies || slot>=Field<unsigned>(world,0x40)) return false;
            const auto* body=bodies+size_t(slot)*0xb0u;
            const unsigned current=Field<unsigned>(body,0x50);
            if ((current&0xffffffu)!=slot || !(Field<unsigned>(body,0x54)&3u)) return false;
            // Same body flags as Climb::Probe. Never anchor to dynamic or keyframed bodies.
            if (fixedOnly && (Field<unsigned>(body,0x54)&7u)!=1u) return false;
            // hkTransform stores three padded basis columns and translation.
            for(unsigned i=0;i<3;++i) {
                axes[i].x=Field<float>(body,i*16);
                axes[i].y=Field<float>(body,i*16+4);
                axes[i].z=Field<float>(body,i*16+8);
            }
            pos.x=Field<float>(body,0x30);
            pos.y=Field<float>(body,0x34);
            pos.z=Field<float>(body,0x38);
            if (!std::isfinite(pos.Dot(pos)) || bodies!=Field<const unsigned char*>(world,0x38)
                || current!=Field<unsigned>(body,0x50)) return false;
            id=current;
            return true;
        } __except(1) { return false; }
    }

    namespace {
        using RemoveCmd=void(*)(void*,const unsigned*,const unsigned*);
        RemoveCmd removeJoint{};
        // Same dispatcher as the engine's physics-system removal loop
        // (Address Library 125688). Command 26 locks or queues as needed.
        void BindRemoval() {
            constexpr std::uint8_t head[]={0x48,0x89,0x54,0x24,0x10,0x53,0x55,0x56,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x40,0x49,0x8b,0xd8};
            constexpr std::uint8_t queue[]={0xc7,0x40,0x14,0x1a,0,0,0,0x89,0x48,0x18};
            constexpr std::uint8_t caller[]={0x48,0x8b,0x8d,0x60,0x0b,0,0,0x89,0x44,0x24,0x70,0xe8,0x95,0xc8,3,0};
            auto fn=REL::ID(126193).address();
            auto site=REL::ID(125688).address()+0x14b;
            if(fn && SFCF::Sig::BytesMatch(fn,head,"ChainJoint") &&
               SFCF::Sig::BytesMatch(fn+0x199,queue,"ChainJoint") &&
               SFCF::Sig::BytesMatch(site,caller,"ChainJoint") && site+sizeof(caller)+0x3c895==fn)
                removeJoint=reinterpret_cast<RemoveCmd>(fn);
        }
    }
    bool Linked(void* world,RE::NiAVObject* node,unsigned a,unsigned b) {
        if(!world || !node || !IsNpCollision(node->collisionObject.get())) return false;
        __try {
            return WeaveBody::Joint(node->collisionObject.get(),world,a,b)!=kInvalidBodyId;
        } __except(1) {return false;}
    }

    bool SeverLink(void* world,RE::NiAVObject* node,unsigned a,unsigned b) {
        if(!removeJoint || !world || !node || !IsNpCollision(node->collisionObject.get())) return false;
        unsigned id=kInvalidBodyId;
        void* queue=nullptr;
        __try {
            const auto* tables=static_cast<const std::uintptr_t*>(world);
            if(tables[0]!=RE::VTABLE::hknpBSWorld[1].address() ||
               tables[3]!=RE::VTABLE::hknpBSWorld[2].address() ||
               tables[4]!=RE::VTABLE::hknpBSWorld[0].address()) return false;
            queue=WeaveBody::Field<void*>(world,0xb60);
            if(!queue || WeaveBody::Field<void*>(queue,0x1d0)!=world) return false;
            auto* col=node->collisionObject.get();
            id=WeaveBody::Joint(col,world,a,b);
            if(id==kInvalidBodyId || WeaveBody::Joint(col,world,a,b)!=id) return false;
        } __except(1) {return false;}
        unsigned command=26;
        removeJoint(queue,&command,&id);
        return true;
    }

    bool DriveLink(void* world, RE::NiAVObject* node, std::uint32_t expected, const RE::NiPoint3& velocity)
    {
        return world && node && expected!=kInvalidBodyId &&
            ResolveBody(node->collisionObject.get(),world)==expected &&
            DispatchVelocity(world,expected,velocity);
    }

    void Init()
	{
		(void)WorldRay::Init();
		const auto addr = ResolveLinVel();
		if (addr) {
			g_setLinVel = reinterpret_cast<SetLinVelFn>(addr);
            BindRemoval();
            if(removeJoint) ChainDynamics::Native::Install();
			REX::INFO(
				"[Havok] BS world velocity wrapper bound at {:#x}. "
				"NPWorld(ExtraHavok+0x18â†’+0x50), BodyId(system slot to world ID). "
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
		return FindBody(a_ref, NPWorldOf(a_ref), kInvalidBodyId);
	}

	bool BranchOwnsBody(RE::NiAVObject* root, void* world, std::uint32_t index)
	{
		return world && index<0xffffffu && BodyIdFromNode(root,0,world,index)!=kInvalidBodyId;
	}

	bool OwnsBody(RE::TESObjectREFR* ref, std::uint32_t index)
	{
		return index < 0xffffffu && FindBody(ref, NPWorldOf(ref), index) != kInvalidBodyId;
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
				"[Havok] PlaceKinematicBox unmapped â€” bhkAddBodiesCommand (sizeof 0x48, "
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
