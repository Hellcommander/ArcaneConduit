#include "Muzzle.h"
#include "AdaptiveWhip.h"
#include "../../CreatureMount/src/LivingHull.h"
#include "WeaponRunes.h"
#include "RoboKitten.h"

#include "WorldRay.h"

#include "RE/A/Actor.h"
#include "RE/B/BSFixedString.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiNode.h"
#include "RE/P/PlayerCamera.h"

#include "REX/LOG.h"

#include <chrono>
#include <cmath>

namespace ARC::Muzzle
{
	namespace
	{
		// Actor vfunc 171 (0xAB) = Get3D(out, firstPerson) on 1.16.244; the
		// TrueFirstPerson plugin and the game's own SetAlpha use it the same way.
		constexpr std::size_t kGet3DFirstPersonSlot = 171;
		// A muzzle further than this from the caster's feet is not theirs.
		constexpr float kMaxReach = 3.0f;  // metres
		// How far the view ray looks for something to converge on.
		constexpr float kAimRay = 250.0f;  // metres
		// No hit: converge on a point this far down the view.
		constexpr float kAimFallback = 60.0f;  // metres
		// Cover this far past the gun still counts as "held over / around".
		constexpr float kCoverSkip = 0.6f;  // metres

		[[nodiscard]] RE::NiAVObject* BodyRoot(RE::Actor* a_actor)
		{
			const auto  lock = a_actor->loadedData.LockRead();
			const auto* data = *lock;
			return data ? data->data3D.get() : nullptr;
		}

		[[nodiscard]] RE::NiAVObject* FirstPersonRoot(RE::Actor* a_actor)
		{
			using Fn = RE::NiPointer<RE::NiAVObject>* (*)(RE::Actor*, RE::NiPointer<RE::NiAVObject>*, bool);
			auto** vtbl = *reinterpret_cast<void***>(a_actor);
			RE::NiPointer<RE::NiAVObject> out;
			reinterpret_cast<Fn>(vtbl[kGet3DFirstPersonSlot])(a_actor, &out, true);
			return out.get();  // the actor keeps it alive
		}

		[[nodiscard]] bool PlayerFirstPerson()
		{
			auto* cam = RE::PlayerCamera::GetSingleton();
			return cam && cam->cameraRoot && (cam->IsInFirstPerson() || cam->QCameraEquals(RE::CameraState::kIronSights));
		}

		// The view ray (cameraRoot forward = local +Y, as WorldRay/FluidProbe read it).
		// First person, iron sights, and the plain third-person camera (over the
		// shoulder, e.g. Tactical Cover's blind fire and peeks), so the shot from
		// the gun lands on the crosshair either way.
		[[nodiscard]] bool CameraRay(RE::NiPoint3& a_origin, RE::NiPoint3& a_dir)
		{
			auto* cam = RE::PlayerCamera::GetSingleton();
			if (!PlayerFirstPerson() && !(cam && cam->cameraRoot && cam->IsInThirdPerson())) {
				return false;
			}
			auto* root = RE::PlayerCamera::GetSingleton()->cameraRoot.get();
			if (!root) {
				return false;
			}
			const auto& t = root->world;
			a_dir = t.rotate * RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			if (a_dir.Unitize() <= 0.0f) {
				return false;
			}
			a_origin = t.translate;
			return true;
		}

		// Animation writes local transforms before the scene graph refreshes
		// world transforms. Resolve the active exit from the spine this frame.
		[[nodiscard]] bool ConduitExit(RE::NiAVObject* hand, RE::NiAVObject* marker, RE::NiPoint3& out)
		{
			static const RE::BSFixedString frameName{ "ArcStock_frame" };
			auto* frame = hand->GetObjectByName(frameName);
			if (!frame || !frame->parent) return false;
			auto* spine = frame->parent;
			auto* exit = marker && marker->parent == spine ? marker : nullptr;
			if (frame->flags & 1) {
				static const RE::BSFixedString exits[] = {
					RE::BSFixedString{ "ArcKit_launcher_ProjectileNode" },
					RE::BSFixedString{ "ArcKit_forearm_ProjectileNode" },
					RE::BSFixedString{ "ArcKit_smg_ProjectileNode" },
					RE::BSFixedString{ "ArcKit_bow_ProjectileNode" },
					RE::BSFixedString{ "ArcKit_sling_ProjectileNode" }
				};
				for (const auto& name : exits) {
					auto* candidate = spine->GetObjectByName(name);
					if (!candidate || !candidate->parent) continue;
					auto* group = candidate->parent;
					// The ram and the forearm slide each add one moving pivot.
					if (group->parent != spine) group = group->parent;
					if (!group || group->parent != spine || (group->flags & 1)) continue;
					exit = candidate;
					break;
				}
			}
			if (!exit) return false;
			auto point = exit->local.translate;
			auto* parent = exit->parent;
			for (int depth = 0; parent && parent != spine && depth < 2; ++depth) {
				const auto& local = parent->local;
				point = local.translate + local.rotate * (point * local.scale);
				parent = parent->parent;
			}
			if (parent != spine) return false;
			const auto& world = spine->world;
			out = world.translate + world.rotate * (point * world.scale);
			return true;
		}

		[[nodiscard]] bool MuzzleIn(RE::NiAVObject* a_root, RE::NiPoint3& a_out, const RE::NiPoint3& feet, bool left)
		{
			if (!a_root) {
				return false;
			}
			static const RE::BSFixedString kWeapon{ "Weapon" };
			static const RE::BSFixedString kProjectile{ "ProjectileNode" };
            static const RE::BSFixedString kWeaponLeft{ "WeaponLeft" };
			auto* hand = a_root->GetObjectByName(left ? kWeaponLeft : kWeapon);
			auto* node = hand ? hand->GetObjectByName(kProjectile) : nullptr;
			if (!hand) return false;
            // Only a moving segmented socket may exceed the ordinary gun limit.
            // Reject stale or detached markers, including during camera swaps.
            for(const auto& rig:AdaptiveWhip::profiles) {
                auto* core=hand->GetObjectByName(RE::BSFixedString{rig.core.data()});
                if(!core) continue;
                if(!node || node->parent!=core->parent || !node->parent ||
                    !(node->local.scale>.001f && core->local.scale>.001f)) return false;
                const auto at=node->world.translate;
                if(!AdaptiveWhip::validSocket(at.GetDistance(feet),at.GetDistance(core->world.translate))) return false;
                a_out=at;
                return true;
            }
			RE::NiPoint3 current;
			if (ConduitExit(hand, node, current)) {
				const float reach = current.GetDistance(feet);
				if (std::isfinite(reach) && reach > 0.001f && reach <= kMaxReach) {
					a_out = current;
					return true;
				}
			}
			if (!node) return false;
			a_out = node->world.translate;
			const float distance = a_out.GetDistance(feet);
			return std::isfinite(distance) && distance > 0.001f && distance <= kMaxReach;
		}
	}

	RE::NiAVObject* ViewModel(RE::Actor* player)
	{
		return player && PlayerFirstPerson() ? FirstPersonRoot(player) : nullptr;
	}

    bool SlingFork(RE::Actor* player,bool left,Fork& result)
    {
        if(!player)return false;
        static const RE::BSFixedString mainHand{"Weapon"},offHand{"WeaponLeft"},group{"ArcKit_sling"};
        static const RE::BSFixedString a{"ArcKit_sling_CordA"},b{"ArcKit_sling_CordB"},nock{"ArcKit_sling_ProjectileNode"};
        auto read=[&](RE::NiAVObject* root){
            auto* hand=root?root->GetObjectByName(left?offHand:mainHand):nullptr;
            auto* kit=hand?hand->GetObjectByName(group):nullptr;
            if(!kit || (kit->flags&1))return false;
            auto* upper=kit->GetObjectByName(a);
            auto* lower=kit->GetObjectByName(b);
            auto* marker=kit->GetObjectByName(nock);
            if(!upper || !lower || !marker || upper->parent!=kit || lower->parent!=kit || marker->parent!=kit)return false;
            const auto& world=kit->world;
            auto point=[&](auto* node){return world.translate+world.rotate*(node->local.translate*world.scale);};
            result.nock=point(marker);
            result.shoe[0]=point(upper);
            result.shoe[1]=point(lower);
            result.forward=world.rotate*RE::NiPoint3{0,1,0};
            result.lateral=world.rotate*RE::NiPoint3{1,0,0};
            const float reach=result.nock.GetDistance(player->GetPosition());
            const float gap=result.shoe[0].GetDistance(result.shoe[1]);
            return reach>.001f && reach<=kMaxReach && gap>.01f && gap<.3f &&
                result.forward.Unitize()>.01f && result.lateral.Unitize()>.01f;
        };
        // FP and body rigs coexist. Only one may emit per missile.
        return read(ViewModel(player)) || read(BodyRoot(player));
    }

    bool Mouth(RE::Actor* actor, RE::NiPoint3& origin, RE::NiPoint3& direction)
    {
        if(!actor || actor->IsPlayerRef() || !CMT::Living::Bound(actor)) return false;
        auto* root=BodyRoot(actor);
        auto* node=root?root->GetObjectByName(RE::BSFixedString{"Living_MouthCast"}):nullptr;
        if(!node || !(node->world.scale>0)) return false;
        origin=node->world.translate;
        direction=node->world.rotate*RE::NiPoint3{0,1,0};
        return direction.Unitize()>0 && std::isfinite(origin.x) && std::isfinite(origin.y) && std::isfinite(origin.z);
    }

	RE::NiPoint3 From(RE::Actor* a_caster, const RE::NiPoint3& a_fallback)
	{
        RE::NiPoint3 mouth,axis;
        if(Mouth(a_caster,mouth,axis)) return mouth;
		if (!a_caster) {
			return a_fallback;
		}
		// Robo-Kitten: the tail is its only ranged weapon; shots leave from Sensor_TailTip (2026-12-09).
		if (!a_caster->IsPlayerRef() && RoboKitten::IsKittenActor(a_caster)) {
			RE::NiPoint3 tip;
			if (RoboKitten::TailMuzzle(a_caster, tip)) {
				return tip;
			}
		}
		RE::NiPoint3 at;
		bool         found = false;
		bool         firstPerson = false;
        const bool left = a_caster->IsPlayerRef() && WeaponRunes::IsLeft();
		if (a_caster->IsPlayerRef() && PlayerFirstPerson()) {
			found = MuzzleIn(FirstPersonRoot(a_caster), at, a_caster->GetPosition(), left);
			firstPerson = found;
		}
		if (!found) {
			found = MuzzleIn(BodyRoot(a_caster), at, a_caster->GetPosition(), left);
		}
		if (!found) {
			return a_fallback;
		}
		static int logged = 0;
		if (logged < 6) {
			++logged;
			REX::INFO("[Muzzle] cast from the {} gun at ({:.2f}, {:.2f}, {:.2f}) instead of ({:.2f}, {:.2f}, {:.2f}).",
				firstPerson ? "first-person" : "body", at.x, at.y, at.z, a_fallback.x, a_fallback.y, a_fallback.z);
		}
		return at;
	}

	RE::NiPoint3 Converge(RE::Actor* a_caster, const RE::NiPoint3& a_origin, const RE::NiPoint3& a_fallback)
	{
        RE::NiPoint3 mouth,axis;
        if(Mouth(a_caster,mouth,axis)) return axis;
		if (!a_caster || !a_caster->IsPlayerRef()) {
			return a_fallback;
		}
		RE::NiPoint3 eye;
		RE::NiPoint3 look;
		if (!CameraRay(eye, look)) {
			return a_fallback;
		}
		// One ray per short window: streams and breaths call this every frame.
		static auto         last = std::chrono::steady_clock::time_point{};
		static RE::NiPoint3 lastEye{};
		static RE::NiPoint3 lastLook{};
		static RE::NiPoint3 target{};
		const auto          now = std::chrono::steady_clock::now();
		const bool          fresh = now - last < std::chrono::milliseconds(40) && eye.GetDistance(lastEye) < 0.05f &&
		                   look.Dot(lastLook) > 0.9999f;
		if (!fresh) {
			last = now;
			lastEye = eye;
			lastLook = look;
			target = eye + look * kAimFallback;
			if (WorldRay::Ready()) {
				// Start past the player's own capsule.
				auto hit = WorldRay::Cast(eye + look * 0.6f, eye + look * kAimRay);
				// Cover right in front (closer than just past the gun) is what the
				// gun is held over or around: aim at what lies beyond it.
				const float skip = a_origin.GetDistance(eye) + kCoverSkip;
				// (In third person the ray can also meet your own body first.)
				for (int i = 0; i < 3 && hit.hit && hit.point.GetDistance(eye) < skip; ++i) {
					hit = WorldRay::Cast(hit.point + look * 0.25f, eye + look * kAimRay);
				}
				if (hit.hit && hit.point.GetDistance(eye) > 1.0f) {
					target = hit.point;
				}
			}
		}
		auto dir = target - a_origin;
		if (dir.Unitize() <= 0.0f || dir.Dot(look) < 0.5f) {
			// Target behind or beside the gun (point blank): keep the view direction.
			return look;
		}
		return dir;
	}
}
