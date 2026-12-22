#include "WhaleGrazing.h"
#include "DynamicAV.h"
#include "LivingVitals.h"
#include "../../ArcaneConduit/src/Anchorage.h"
#include "../../ArcaneConduit/src/SummonActors.h"
#include "VmBridge.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESBoundObject.h"
#include <algorithm>
#include <vector>
#include <mutex>

#include "ActorBridge.h"
#include "Biometal.h"
#include "Organs.h"
#include "ShipEntity.h"
#include "VoidSquid.h"

#include "Mount.h"
#include "RE/P/Projectile.h"
#include "RE/B/BSContainer.h"
#include "UnityEgg.h"
#include "Util/EditorIDIndex.h"
#include "../../CreatureMount/src/LivingHull.h"

#include "RE/A/Actor.h"
#include "RE/B/BSScriptUtil.h"
#include "RE/B/BSFixedString.h"
#include "RE/G/GameVM.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"
#include "SFSE/API.h"

#include <string_view>

namespace SWP::VmBridge
{
	namespace
	{
		constexpr auto kAnimal = "arc_livinghud";
		using Texts = std::vector<RE::BSFixedString>;
		using Refs=std::vector<RE::TESObjectREFR*>;
		Refs CabinStorage(std::monostate,RE::TESObjectCELL* cell){
			Refs found;
			if(cell && cell->IsInterior()){
				cell->ForEachReference([&](const RE::NiPointer<RE::TESObjectREFR>& ref){
					if(ref && !ref->IsDisabled() && !ref->IsDeleted()){
						auto base=ref->GetBaseObject();
						if(base && base->GetFormType()==RE::FormType::kCONT) found.push_back(ref.get());
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			return found;
		}
		// Door status is read by Papyrus after the cell enumeration lock is released.
		// Return transient IDs only. Resolve them again in the VM and never retain
		// a summoned actor across frames. Query the registry outside the cell lock.
		std::vector<int> cabinActors(std::monostate,RE::TESObjectREFR* anchor,bool deck){
			std::vector<int> found;
			if(!anchor || anchor->IsDeleted() || anchor->IsDisabled() || !anchor->parentCell) return found;
			auto* cell=anchor->parentCell;
			if(!deck && !cell->IsInterior()) return found;
			auto visit=[&](const RE::NiPointer<RE::TESObjectREFR>& ref){
				if(ref && ref.get()!=anchor && ref->As<RE::Actor>() && !ref->IsDeleted() && !ref->IsDisabled()){
					found.push_back(static_cast<int>(ref->GetFormID()));
					found.push_back(0);
				}
				return RE::BSContainer::ForEachResult::kContinue;
			};
			if(deck){
				const auto p=anchor->GetPosition();
				cell->ForEachReferenceInRange(RE::NiPoint3A(p.x,p.y,p.z),32.f,visit);
			}else cell->ForEachReference(visit);
			for(std::size_t i=0;i<found.size();i+=2)
				found[i+1]=ARC::SummonActors::live.HasActor(static_cast<unsigned>(found[i]));
			return found;
		}
		Refs cabinFixtures(std::monostate,RE::TESObjectCELL* cell){
			Refs found;
			if(!cell || !cell->IsInterior()) return found;
			cell->ForEachReference([&](const RE::NiPointer<RE::TESObjectREFR>& ref){
				if(ref && !ref->IsDeleted() && !ref->IsDisabled()){
					auto base=ref->GetBaseObject();
					if(base){
						const auto type=base->GetFormType();
						if(type==RE::FormType::kDOOR || type==RE::FormType::kFURN || type==RE::FormType::kCONT)
							found.push_back(ref.get());
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return found;
		}
		void RegisterLockers(std::monostate,RE::TESObjectREFR* ship,Refs refs){
			ShipEntity::RegisterLockers(ship,refs);
		}
		std::vector<int> StorageStep(std::monostate,RE::TESObjectREFR* ship,RE::BSFixedString token,
			RE::TESObjectREFR* destination,bool empty,bool fallback){
			return ShipEntity::StorageStep(ship,token.c_str(),destination,empty,fallback);
		}
		RE::TESForm* HatchBase(std::monostate,RE::BSFixedString token){return ShipEntity::HatchBase(token.c_str());}
		RE::TESForm* Original(std::monostate,RE::TESForm* form){return ShipEntity::OriginalHull(form);}
		Texts EggCommand(std::monostate, int action, RE::TESObjectREFR* ship, int preset, Texts fields, RE::TESForm* leveled)
		{
			std::vector<std::string> args;
			for (auto& f : fields) args.emplace_back(f.c_str() ? f.c_str() : "");
			Texts result;
			for (auto& s : ShipEntity::UnityEgg(action,ship,preset,args,leveled)) result.emplace_back(s.c_str());
			return result;
		}

		RE::BSFixedString PartKey(std::monostate, RE::TESObjectREFR* ship, RE::TESObjectREFR* part)
		{
			if (!ship || !part || part->IsDeleted()) return {};
			auto base=part->GetBaseObject();
			auto* id=base ? base->GetFormEditorID() : nullptr;
			const auto fallback=base && (!id || !*id) ? std::string(SFCF::EditorIDIndex::EditorIDOf(base->GetFormID())) : std::string{};
			if (!id || !*id) id=fallback.c_str();
			if (!*id) return {};
			const auto p=part->GetPosition()-ship->GetPosition();
			const float c=std::cos(ship->GetAngleZ()), s=std::sin(ship->GetAngleZ());
			return RE::BSFixedString(std::format("{}|{}|{}|{}",id,std::lround(4*(p.x*c-p.y*s)),
				std::lround(4*(p.x*s+p.y*c)),std::lround(4*p.z)).c_str());
		}

		bool Incoming(std::monostate, RE::TESObjectREFR* body, float radius)
		{
			if (!body || !body->parentCell || body->IsDisabled() || body->IsDeleted()) return false;
			const auto pos=body->GetPosition();
			bool danger=false;
			body->parentCell->ForEachReferenceInRange(RE::NiPoint3A(pos.x,pos.y,pos.z),radius>10 ? 600.f : 120.f,
				[&](const RE::NiPointer<RE::TESObjectREFR>& ref){
					auto* shot=ref ? ref->As<RE::Projectile>() : nullptr;
					if (!danger && shot && !shot->IsDisabled() && !shot->IsDeleted()){
						const auto delta=shot->GetPosition()-pos;
						const auto v=shot->velocity;
						danger=Egg::inbound(delta.Dot(v),v.Dot(v),delta.Dot(delta),radius);
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			return danger;
		}
		std::mutex seatLock;
		std::uint32_t seatShip{}, focusId{};
		int seatSequence{};
		bool visible{};

		std::vector<float> BondState(std::monostate, RE::TESObjectREFR* ship, std::int32_t action)
		{
			return ShipEntity::BondState(ship, action);
		}

		// The quest validates the home vessel, live bond and travel conditions.
		// Use its ship reference even when the pilot is walking in the cabin.
		float RiftEssence(std::monostate, RE::TESObjectREFR* ship, std::int32_t action, float before)
		{
			namespace dav = SFCF::DynamicAV;
			namespace nav = ARC::Anchorage;
			constexpr float cost = 250.f;
			const auto av = dav::Find(Animal::essenceName);
			if (!ship || ship->IsDeleted() || !av || !dav::AppliesTo(ship, av)) return -1.f;
			if (action == 0) return dav::Get(ship, av);
			if (action == 1) {
				if (!nav::Enabled() || !nav::WarpMarker() || nav::PlayerInSystem()) return -1.f;
				if (nav::CurrentPhase() == nav::Phase::kLockdown) return -2.f;
				float balance{};
				return dav::TrySpendStored(ship, av, cost, balance) ? balance : -3.f;
			}
			if (action == 2 && before >= cost && before <= Animal::essenceMax) {
				const float missing = before - dav::Get(ship, av);
				if (missing <= 0.f) return 0.f;
				const float refund = std::min(cost, missing);
				if (dav::Restore(ship, av, refund)) return refund;
			}
			return -1.f;
		}

		bool SurfaceHelm(std::monostate, RE::TESObjectREFR* ship)
		{
			return ship && CMT::Living::SurfacePilotBody(ship->GetFormID()) != 0;
		}

		std::int32_t SyncSeat(std::monostate, std::int32_t sequence, bool seated, RE::TESObjectREFR* target)
		{
			std::scoped_lock lock(seatLock);
			if (sequence != seatSequence) return -1;
			focusId = seated && target ? target->GetFormID() : 0;
			const bool open = seated && seatShip != 0;
			if (visible == open) return 0;
			visible = open;
			return open ? 1 : 2;
		}

		constexpr auto kScript = "swp_shipweaponbridge";

		void NativeTestFireMappedWeapon(std::monostate)
		{
			ActorBridge::TestFireFirstMappedWeapon();
		}

		[[nodiscard]] RE::TESObjectREFR* ResolveShip(RE::TESObjectREFR* a_ship)
		{
			if (a_ship) {
				return a_ship;
			}
			auto* player = RE::PlayerCharacter::GetSingleton();
			return player ? player->GetSpaceship() : nullptr;
		}

		[[nodiscard]] OrganId ClampOrgan(std::int32_t a_id)
		{
			if (a_id < 0 || a_id >= static_cast<std::int32_t>(OrganId::Count)) {
				return OrganId::Heart;
			}
			return static_cast<OrganId>(a_id);
		}

		float NativeGetInstability(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::Instability(ResolveShip(a_ship));
		}

		float NativeGetThrust(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::Thrust(ResolveShip(a_ship));
		}

		float NativeGetPulse(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::Pulse(ResolveShip(a_ship));
		}

		float NativeGetLungPressure(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::LungPressure(ResolveShip(a_ship));
		}

		void NativeSetLungPressure(std::monostate, RE::TESObjectREFR* a_ship, float a_pressure)
		{
			if (auto* ship = ResolveShip(a_ship)) {
				ShipEntity::SetLungPressure(ship, a_pressure);
			}
		}

		RE::BSFixedString NativeGetOrganStatus(std::monostate, RE::TESObjectREFR* a_ship, std::int32_t a_organ)
		{
			auto* ship = ResolveShip(a_ship);
			if (!ship) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ ShipEntity::DescribeOrgan(ship, ClampOrgan(a_organ)).c_str() };
		}

		std::int32_t NativeGetOrganCorruption(std::monostate, RE::TESObjectREFR* a_ship, std::int32_t a_organ)
		{
			return ShipEntity::OrganCorruption(ResolveShip(a_ship), ClampOrgan(a_organ));
		}

		float NativeGetOrganHealth(std::monostate, RE::TESObjectREFR* a_ship, std::int32_t a_organ)
		{
			return ShipEntity::OrganHealth(ResolveShip(a_ship), ClampOrgan(a_organ));
		}

		float NativeGetOrganLoad(std::monostate, RE::TESObjectREFR* a_ship, std::int32_t a_organ)
		{
			return ShipEntity::OrganLoad(ResolveShip(a_ship), ClampOrgan(a_organ));
		}

		float NativeGetSignature(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::Signature(ResolveShip(a_ship));
		}

		bool NativeIsOverloaded(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::IsOverloaded(ResolveShip(a_ship));
		}

		bool NativeIsMutating(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::IsMutating(ResolveShip(a_ship));
		}

		RE::BSFixedString NativeDescribeShip(std::monostate, RE::TESObjectREFR* a_ship)
		{
			auto* ship = ResolveShip(a_ship);
			if (!ship) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ ShipEntity::DescribeShip(ship).c_str() };
		}

		bool NativePulseKick(std::monostate, RE::TESObjectREFR* a_ship)
		{
			if (auto* ship = ResolveShip(a_ship)) {
				return ShipEntity::PulseKick(ship);
			}
			return false;
		}

		std::int32_t NativeGetBiometalLevel(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::Level(ResolveShip(a_ship));
		}

		std::int32_t NativeGetBiometalRank(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::Rank(ResolveShip(a_ship));
		}

		float NativeGetBiometalXp(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::Xp(ResolveShip(a_ship));
		}

		float NativeGetBiometalXpNeed(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::XpNeed(ResolveShip(a_ship));
		}

		RE::BSFixedString NativeGetRankName(std::monostate, RE::TESObjectREFR* a_ship)
		{
			auto* ship = ResolveShip(a_ship);
			if (!ship) {
				return RE::BSFixedString{ "Hatchling" };
			}
			return RE::BSFixedString{ Biometal::RankName(ShipEntity::Rank(ship)).data() };
		}

		bool NativeGrantGrowth(std::monostate, RE::TESObjectREFR* a_ship, float a_xp)
		{
			if (auto* ship = ResolveShip(a_ship)) {
				return ShipEntity::GrantGrowth(ship, a_xp);
			}
			return false;
		}

		float NativeGetAether(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetAether(ResolveShip(a_ship));
		}

		float NativeGetAetherMax(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetAetherMax(ResolveShip(a_ship));
		}

		float NativeGetAetherRegen(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetAetherRegen(ResolveShip(a_ship));
		}

		float NativeGetAetherFill(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetAetherFill(ResolveShip(a_ship));
		}

		bool NativeGrantAether(std::monostate, RE::TESObjectREFR* a_ship, float a_amount)
		{
			if (auto* ship = ResolveShip(a_ship)) {
				return ShipEntity::GrantAether(ship, a_amount);
			}
			return false;
		}

		RE::BSFixedString NativeGetHullFamily(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return RE::BSFixedString{ ShipEntity::GetHullFamily(ResolveShip(a_ship)).c_str() };
		}

		bool NativeSetHullFamily(std::monostate, RE::TESObjectREFR* a_ship, RE::BSFixedString a_id)
		{
			const auto id = a_id.c_str() ? std::string_view{ a_id.c_str() } : std::string_view{};
			if (auto* ship = ResolveShip(a_ship)) {
				return ShipEntity::SetHullFamily(ship, id);
			}
			return false;
		}

		std::int32_t NativeGetEggStock(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetEggStock(ResolveShip(a_ship));
		}

		std::int32_t NativeGetEggCapacity(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetEggCapacity(ResolveShip(a_ship));
		}

		std::int32_t NativeGetWeaponClass(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetWeaponClass(ResolveShip(a_ship));
		}

		RE::BSFixedString NativeDescribeWeapon(std::monostate, RE::TESObjectREFR* a_ship)
		{
			auto* ship = ResolveShip(a_ship);
			if (!ship) {
				return RE::BSFixedString{ "" };
			}
			return RE::BSFixedString{ ShipEntity::DescribeWeapon(ship).c_str() };
		}

		std::int32_t NativeGetHexIndex(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetHexIndex(ResolveShip(a_ship));
		}

		float NativeGetHexOffsetX(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetHexOffsetX(ResolveShip(a_ship));
		}

		float NativeGetHexOffsetY(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetHexOffsetY(ResolveShip(a_ship));
		}

		float NativeGetHexCooldown(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetHexCooldown(ResolveShip(a_ship));
		}

		bool NativeSetHexIndex(std::monostate, RE::TESObjectREFR* a_ship, std::int32_t a_index)
		{
			if (auto* ship = ResolveShip(a_ship)) {
				return ShipEntity::SetHexIndex(ship, a_index);
			}
			return false;
		}

		bool NativeVentBloom(std::monostate, RE::TESObjectREFR* a_ship)
		{
			if (auto* ship = ResolveShip(a_ship)) {
				return ShipEntity::VentBloom(ship);
			}
			return false;
		}

		bool NativeVentRift(std::monostate, RE::TESObjectREFR* a_ship)
		{
			if (auto* ship = ResolveShip(a_ship)) {
				return ShipEntity::VentRift(ship);
			}
			return false;
		}

		bool NativeShouldVent(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::ShouldVent(ResolveShip(a_ship));
		}

		float NativeGetVentCooldown(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetVentCooldown(ResolveShip(a_ship));
		}

		RE::BSFixedString NativePreviewWeapon(std::monostate, RE::TESObjectREFR* a_ship, RE::BSFixedString a_editorID)
		{
			const auto id = a_editorID.c_str() ? std::string_view{ a_editorID.c_str() } : std::string_view{};
			return RE::BSFixedString{ ShipEntity::PreviewWeapon(ResolveShip(a_ship), id).c_str() };
		}

		[[nodiscard]] RE::TESObjectREFR* ResolveVoidHost(RE::TESObjectREFR* a_host)
		{
			if (a_host) {
				return a_host;
			}
			if (CMT::IsMounted()) {
				return CMT::CurrentMount();
			}
			return nullptr;
		}

		[[nodiscard]] VoidSquid::TentacleBehavior ClampBehavior(std::int32_t a_behavior)
		{
			if (a_behavior < 0 || a_behavior >= static_cast<std::int32_t>(VoidSquid::TentacleBehavior::Count)) {
				return VoidSquid::TentacleBehavior::VoidLash;
			}
			return static_cast<VoidSquid::TentacleBehavior>(a_behavior);
		}

		bool NativeBindVoidSquid(std::monostate, RE::TESObjectREFR* a_host)
		{
			auto* host = ResolveVoidHost(a_host);
			auto* actor = host ? host->As<RE::Actor>() : nullptr;
			return actor && VoidSquid::Bind(actor, true);
		}

		RE::BSFixedString NativeDescribeVoidSquid(std::monostate, RE::TESObjectREFR* a_host)
		{
			return RE::BSFixedString{ VoidSquid::Describe(ResolveVoidHost(a_host)).c_str() };
		}

		std::int32_t NativeGetVoidSquidTentacleCount(std::monostate, RE::TESObjectREFR* a_host)
		{
			return VoidSquid::GetTentacleCount(ResolveVoidHost(a_host));
		}

		float NativeGetVoidSquidTentacleHealth(std::monostate, RE::TESObjectREFR* a_host, std::int32_t a_slot)
		{
			return VoidSquid::GetTentacleHealth(ResolveVoidHost(a_host), a_slot);
		}

		float NativeGetVoidSquidTentacleCooldown(std::monostate, RE::TESObjectREFR* a_host, std::int32_t a_slot)
		{
			return VoidSquid::GetTentacleCooldown(ResolveVoidHost(a_host), a_slot);
		}

		bool NativePerformVoidTentacle(std::monostate, RE::TESObjectREFR* a_host, std::int32_t a_slot, std::int32_t a_behavior)
		{
			return VoidSquid::PerformTentacle(ResolveVoidHost(a_host), a_slot, ClampBehavior(a_behavior));
		}

		bool NativePerformVoidGrasp(std::monostate, RE::TESObjectREFR* a_host)
		{
			return VoidSquid::PerformGrasp(ResolveVoidHost(a_host));
		}

		bool NativePerformVoidBeak(std::monostate, RE::TESObjectREFR* a_host)
		{
			return VoidSquid::PerformBeak(ResolveVoidHost(a_host));
		}

		bool NativeHasVoidGrasp(std::monostate, RE::TESObjectREFR* a_host)
		{
			return VoidSquid::HasGrasp(ResolveVoidHost(a_host));
		}

		float NativeGetVoidGraspLeft(std::monostate, RE::TESObjectREFR* a_host)
		{
			return VoidSquid::GetGraspLeft(ResolveVoidHost(a_host));
		}

		float NativeGetHullIntegrity(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetHullIntegrity(ResolveShip(a_ship));
		}

		std::int32_t NativeGetArmorPlateCount(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetArmorPlateCount(ResolveShip(a_ship));
		}

		float NativeGetArmorPlateHealth(std::monostate, RE::TESObjectREFR* a_ship, std::int32_t a_plate)
		{
			return ShipEntity::GetArmorPlateHealth(ResolveShip(a_ship), a_plate);
		}

		RE::BSFixedString NativeGetArmorPlateMaterial(std::monostate, RE::TESObjectREFR* a_ship, std::int32_t a_plate)
		{
			return RE::BSFixedString{ ShipEntity::GetArmorPlateMaterial(ResolveShip(a_ship), a_plate).c_str() };
		}

		RE::BSFixedString NativeDescribeArmor(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return RE::BSFixedString{ ShipEntity::DescribeArmor(ResolveShip(a_ship)).c_str() };
		}

		float NativeGetShield(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetShield(ResolveShip(a_ship));
		}

		bool NativeIsShieldFlickering(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::IsShieldFlickering(ResolveShip(a_ship));
		}

		bool NativeIsShieldOverloaded(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::IsShieldOverloaded(ResolveShip(a_ship));
		}

		RE::BSFixedString NativeDescribeShield(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return RE::BSFixedString{ ShipEntity::DescribeShield(ResolveShip(a_ship)).c_str() };
		}

		RE::BSFixedString NativeDescribeMutation(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return RE::BSFixedString{ ShipEntity::DescribeMutation(ResolveShip(a_ship)).c_str() };
		}

		bool NativeApplyMutagen(std::monostate, RE::TESObjectREFR* a_ship, std::int32_t a_id)
		{
			return ShipEntity::ApplyMutagen(ResolveShip(a_ship), a_id);
		}

		RE::BSFixedString NativeDescribePool(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return RE::BSFixedString{ ShipEntity::DescribePool(ResolveShip(a_ship)).c_str() };
		}

		bool NativePickPoolOffer(std::monostate, RE::TESObjectREFR* a_ship, std::int32_t a_index)
		{
			return ShipEntity::PickPoolOffer(ResolveShip(a_ship), a_index);
		}

		RE::BSFixedString NativeGetChamber(std::monostate, RE::TESObjectREFR* ship)
		{
			return RE::BSFixedString{ ShipEntity::Get(ResolveShip(ship)).chamberId.c_str() };
		}

		RE::BSFixedString NativeGetShieldModule(std::monostate, RE::TESObjectREFR* ship)
		{
			return RE::BSFixedString{ ShipEntity::Get(ResolveShip(ship)).shieldId.c_str() };
		}

		RE::BSFixedString NativeGetSecondary(std::monostate, RE::TESObjectREFR* ship)
		{
			return RE::BSFixedString{ ShipEntity::Get(ResolveShip(ship)).secondary.c_str() };
		}

		float NativeGetSecondaryCooldown(std::monostate, RE::TESObjectREFR* ship)
		{
			return ShipEntity::Get(ResolveShip(ship)).secondaryCooldown;
		}

		RE::BSFixedString NativeDescribeDrift(std::monostate, RE::TESObjectREFR* ship)
		{
			return RE::BSFixedString{ ShipEntity::DescribeDrift(ResolveShip(ship)).c_str() };
		}

		bool NativeSetChamber(std::monostate, RE::TESObjectREFR* ship, RE::BSFixedString id)
		{
			return ShipEntity::EditKit(ResolveShip(ship), ShipEntity::KitEdit::Chamber, id.c_str() ? id.c_str() : "");
		}

		bool NativeSetShieldModule(std::monostate, RE::TESObjectREFR* ship, RE::BSFixedString id)
		{
			return ShipEntity::EditKit(ResolveShip(ship), ShipEntity::KitEdit::Shield, id.c_str() ? id.c_str() : "");
		}

		bool NativeInstallDriftMod(std::monostate, RE::TESObjectREFR* ship, RE::BSFixedString id)
		{
			return ShipEntity::EditKit(ResolveShip(ship), ShipEntity::KitEdit::Install, id.c_str() ? id.c_str() : "");
		}

		bool NativeRemoveDriftMod(std::monostate, RE::TESObjectREFR* ship, RE::BSFixedString id)
		{
			return ShipEntity::EditKit(ResolveShip(ship), ShipEntity::KitEdit::Remove, id.c_str() ? id.c_str() : "");
		}

		bool NativeSetSecondary(std::monostate, RE::TESObjectREFR* ship, RE::BSFixedString id)
		{
			return ShipEntity::EditKit(ResolveShip(ship), ShipEntity::KitEdit::Secondary, id.c_str() ? id.c_str() : "");
		}

		std::int32_t NativeGetMutationLoad(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetMutationLoad(ResolveShip(a_ship));
		}

		std::int32_t NativeGetMutationCapacity(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetMutationCapacity(ResolveShip(a_ship));
		}

		float NativeGetHullScale(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetHullScale(ResolveShip(a_ship));
		}

		bool NativeSetHullScale(std::monostate, RE::TESObjectREFR* a_ship, float a_scale)
		{
			return ShipEntity::SetHullScale(ResolveShip(a_ship), a_scale);
		}

		bool NativePulseHullScale(std::monostate, RE::TESObjectREFR* a_ship, float a_mul, float a_seconds)
		{
			return ShipEntity::PulseHullScale(ResolveShip(a_ship), a_mul, a_seconds);
		}

		std::int32_t NativeGetWeaponSlots(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetWeaponSlots(ResolveShip(a_ship));
		}

		float NativeGetWeaponXp(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetWeaponXp(ResolveShip(a_ship));
		}

		std::vector<RE::TESObjectREFR*> MineralRefs(std::monostate, RE::TESObjectREFR* ship, std::int32_t token, bool rocks)
		{
			std::vector<RE::TESObjectREFR*> refs;
			if (!ship || !ship->parentCell || !ShipEntity::Grazing(ship, token, -1)) return refs;
			const auto origin = ship->GetPosition();
			WhaleGrazing::Scan<RE::NiPointer<RE::TESObjectREFR>> scan;
			ship->parentCell->ForEachReference([&](const RE::NiPointer<RE::TESObjectREFR>& ref) {
				if (ref) {
					const float d2 = origin.GetSquaredDistance(ref->GetPosition());
					if (d2 <= 300.0f * 300.0f) {
						const auto base = ref->GetBaseObject();
						const int kind = base ? WhaleGrazing::MineralKind(base->GetFormID()) : 0;
						if (rocks ? kind == 1 : kind >= 2) scan.Add(d2, ref);
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			scan.Nearest();
			for (const auto& entry : scan.candidates) refs.push_back(entry.ref.get());
			return refs;
		}

		void WasteContacts(std::monostate, RE::TESObjectREFR* ship, std::int32_t ticket, std::vector<RE::TESObjectREFR*> hostiles)
		{
			ShipEntity::WasteContacts(ship, ticket, hostiles);
		}

		bool GrazeStage(std::monostate, RE::TESObjectREFR* ship, std::int32_t token, std::int32_t units)
		{
			return ShipEntity::Grazing(ship, token, units);
		}

		std::vector<RE::TESObjectREFR*> FeedRefs(std::monostate, RE::TESObjectCELL* cell, bool markers)
		{
			std::vector<RE::TESObjectREFR*> refs;
			if (cell) {
				cell->ForEachReference([&](const RE::NiPointer<RE::TESObjectREFR>& ref) {
					if (ref) {
						auto base = ref->GetBaseObject();
						if (markers ? (base && base->GetFormID() == 0x2C0F62) : ref->As<RE::Actor>() != nullptr)
							refs.push_back(ref.get());
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			return refs;
		}

		bool FeedStage(std::monostate, RE::TESObjectREFR* ship, RE::TESObjectREFR* prey, std::int32_t stage, bool recover)
		{
			return ShipEntity::FeedStage(ship, prey, stage, recover);
		}

		bool NativeSwallowPrey(std::monostate, RE::TESObjectREFR* a_ship, RE::TESObjectREFR* a_target)
		{
			return ShipEntity::SwallowPrey(ResolveShip(a_ship), a_target);
		}

		bool NativeHasSwallow(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::HasSwallow(ResolveShip(a_ship));
		}

		float NativeGetSwallowLeft(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return ShipEntity::GetSwallowLeft(ResolveShip(a_ship));
		}

		RE::BSFixedString NativeDescribeSwallow(std::monostate, RE::TESObjectREFR* a_ship)
		{
			return RE::BSFixedString{ ShipEntity::DescribeSwallow(ResolveShip(a_ship)).c_str() };
		}

		void NativeSetOrganMaterial(std::monostate, RE::TESObjectREFR* a_ship, std::int32_t a_organ, RE::BSFixedString a_name)
		{
			if (auto* ship = ResolveShip(a_ship)) {
				const auto name = a_name.c_str() ? std::string_view{ a_name.c_str() } : std::string_view{};
				ShipEntity::SetOrganMaterial(ship, ClampOrgan(a_organ), ParseHullMaterial(name));
			}
		}

		void NativeSetOrganCorruption(std::monostate, RE::TESObjectREFR* a_ship, std::int32_t a_organ, std::int32_t a_kind)
		{
			auto kind = Corruption::None;
			if (a_kind > 0 && a_kind < static_cast<std::int32_t>(Corruption::Count)) {
				kind = static_cast<Corruption>(a_kind);
			}
			if (auto* ship = ResolveShip(a_ship)) {
				ShipEntity::SetOrganCorruption(ship, ClampOrgan(a_organ), kind);
			}
		}

		[[nodiscard]] RE::BSScript::IVirtualMachine* GetVM()
		{
			const auto game = RE::GameVM::GetSingleton();
			return game ? game->GetVM() : nullptr;
		}

		bool DispatchBridgeCall(const char* a_function, const std::function<bool(RE::BSScrapArray<RE::BSScript::Variable>&)>& a_fill, const char* script = kScript)
		{
			auto* vm = GetVM();
			if (!vm) {
				REX::WARN("[VmBridge] virtual machine unavailable.");
				return false;
			}

			const RE::BSFixedString scriptName{ script };
			const RE::BSFixedString functionName{ a_function };

			return vm->DispatchStaticCall(
				scriptName,
				functionName,
				[&](RE::BSScrapArray<RE::BSScript::Variable>& a_args) {
					a_args.clear();
					return a_fill(a_args);
				},
				nullptr,
				0);
		}
	}

	void Register()
	{
		auto* vm = GetVM();
		if (!vm) {
			REX::WARN("[VmBridge] cannot register natives — VM not ready.");
			return;
		}

		vm->BindNativeMethod(kScript, "TestFireMappedWeapon", &NativeTestFireMappedWeapon, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetInstability", &NativeGetInstability, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetThrust", &NativeGetThrust, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetPulse", &NativeGetPulse, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetLungPressure", &NativeGetLungPressure, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetLungPressure", &NativeSetLungPressure, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetOrganStatus", &NativeGetOrganStatus, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetOrganCorruption", &NativeGetOrganCorruption, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetOrganMaterial", &NativeSetOrganMaterial, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetOrganCorruption", &NativeSetOrganCorruption, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetOrganHealth", &NativeGetOrganHealth, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetOrganLoad", &NativeGetOrganLoad, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetSignature", &NativeGetSignature, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsOverloaded", &NativeIsOverloaded, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsMutating", &NativeIsMutating, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeShip", &NativeDescribeShip, std::nullopt, false);
		vm->BindNativeMethod(kScript, "PulseKick", &NativePulseKick, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetBiometalLevel", &NativeGetBiometalLevel, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetBiometalRank", &NativeGetBiometalRank, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetBiometalXp", &NativeGetBiometalXp, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetBiometalXpNeed", &NativeGetBiometalXpNeed, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRankName", &NativeGetRankName, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GrantGrowth", &NativeGrantGrowth, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAether", &NativeGetAether, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAetherMax", &NativeGetAetherMax, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAetherRegen", &NativeGetAetherRegen, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetAetherFill", &NativeGetAetherFill, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GrantAether", &NativeGrantAether, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetHullFamily", &NativeGetHullFamily, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetHullFamily", &NativeSetHullFamily, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetEggStock", &NativeGetEggStock, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetEggCapacity", &NativeGetEggCapacity, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetWeaponClass", &NativeGetWeaponClass, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeWeapon", &NativeDescribeWeapon, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetHexIndex", &NativeGetHexIndex, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetHexOffsetX", &NativeGetHexOffsetX, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetHexOffsetY", &NativeGetHexOffsetY, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetHexCooldown", &NativeGetHexCooldown, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetHexIndex", &NativeSetHexIndex, std::nullopt, false);
		vm->BindNativeMethod(kScript, "VentBloom", &NativeVentBloom, std::nullopt, false);
		vm->BindNativeMethod(kScript, "VentRift", &NativeVentRift, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ShouldVent", &NativeShouldVent, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetVentCooldown", &NativeGetVentCooldown, std::nullopt, false);
		vm->BindNativeMethod(kScript, "PreviewWeapon", &NativePreviewWeapon, std::nullopt, false);
		vm->BindNativeMethod(kScript, "BindVoidSquid", &NativeBindVoidSquid, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeVoidSquid", &NativeDescribeVoidSquid, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetVoidSquidTentacleCount", &NativeGetVoidSquidTentacleCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetVoidSquidTentacleHealth", &NativeGetVoidSquidTentacleHealth, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetVoidSquidTentacleCooldown", &NativeGetVoidSquidTentacleCooldown, std::nullopt, false);
		vm->BindNativeMethod(kScript, "PerformVoidTentacle", &NativePerformVoidTentacle, std::nullopt, false);
		vm->BindNativeMethod(kScript, "PerformVoidGrasp", &NativePerformVoidGrasp, std::nullopt, false);
		vm->BindNativeMethod(kScript, "PerformVoidBeak", &NativePerformVoidBeak, std::nullopt, false);
		vm->BindNativeMethod(kScript, "HasVoidGrasp", &NativeHasVoidGrasp, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetVoidGraspLeft", &NativeGetVoidGraspLeft, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetHullIntegrity", &NativeGetHullIntegrity, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetArmorPlateCount", &NativeGetArmorPlateCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetArmorPlateHealth", &NativeGetArmorPlateHealth, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetArmorPlateMaterial", &NativeGetArmorPlateMaterial, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeArmor", &NativeDescribeArmor, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetShield", &NativeGetShield, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsShieldFlickering", &NativeIsShieldFlickering, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsShieldOverloaded", &NativeIsShieldOverloaded, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeShield", &NativeDescribeShield, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeMutation", &NativeDescribeMutation, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ApplyMutagen", &NativeApplyMutagen, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribePool", &NativeDescribePool, std::nullopt, false);
		vm->BindNativeMethod(kScript, "PickPoolOffer", &NativePickPoolOffer, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetChamber", &NativeGetChamber, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetShieldModule", &NativeGetShieldModule, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetSecondary", &NativeGetSecondary, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetSecondaryCooldown", &NativeGetSecondaryCooldown, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeDrift", &NativeDescribeDrift, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetChamber", &NativeSetChamber, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetShieldModule", &NativeSetShieldModule, std::nullopt, false);
		vm->BindNativeMethod(kScript, "InstallDriftMod", &NativeInstallDriftMod, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RemoveDriftMod", &NativeRemoveDriftMod, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetSecondary", &NativeSetSecondary, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMutationLoad", &NativeGetMutationLoad, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetMutationCapacity", &NativeGetMutationCapacity, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetHullScale", &NativeGetHullScale, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetHullScale", &NativeSetHullScale, std::nullopt, false);
		vm->BindNativeMethod(kScript, "PulseHullScale", &NativePulseHullScale, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetWeaponSlots", &NativeGetWeaponSlots, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetWeaponXp", &NativeGetWeaponXp, std::nullopt, false);
		vm->BindNativeMethod(kScript, "MineralRefs", &MineralRefs, std::nullopt, false);
		vm->BindNativeMethod(kScript, "WasteContacts", &WasteContacts, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GrazeStage", &GrazeStage, std::nullopt, false);
		vm->BindNativeMethod("arc_shipbond", "RiftEssence", &RiftEssence, std::nullopt, false);
		vm->BindNativeMethod("arc_shipbond", "StateOf", &BondState, std::nullopt, false);
		vm->BindNativeMethod(kAnimal, "SyncSeat", &SyncSeat, std::nullopt, false);
		ShipEntity::InstallEggHulls();
		vm->BindNativeMethod("arc_livingdesigner", "CabinActors", &cabinActors, std::nullopt, false);
		vm->BindNativeMethod("arc_livingdesigner", "CabinFixtures", &cabinFixtures, std::nullopt, false);
		vm->BindNativeMethod("arc_unityegg", "CabinStorage", &CabinStorage, std::nullopt, false);
		vm->BindNativeMethod("arc_unityegg", "RegisterLockers", &RegisterLockers, std::nullopt, false);
		vm->BindNativeMethod("arc_unityegg", "StorageStep", &StorageStep, std::nullopt, false);
		vm->BindNativeMethod("arc_unityegg", "HatchBase", &HatchBase, std::nullopt, false);
		vm->BindNativeMethod("arc_unityegg", "Original", &Original, std::nullopt, false);
		vm->BindNativeMethod("arc_unityegg", "LayoutCommand", &EggCommand, std::nullopt, false);
		vm->BindNativeMethod("arc_unityegg", "PartKey", &PartKey, std::nullopt, false);
		vm->BindNativeMethod("arc_unityegg", "Incoming", &Incoming, std::nullopt, false);
		vm->BindNativeMethod(kAnimal, "SurfaceHelm", &SurfaceHelm, std::nullopt, false);
		vm->BindNativeMethod(kScript, "FeedRefs", &FeedRefs, std::nullopt, false);
		vm->BindNativeMethod(kScript, "FeedStage", &FeedStage, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SwallowPrey", &NativeSwallowPrey, std::nullopt, false);
		vm->BindNativeMethod(kScript, "HasSwallow", &NativeHasSwallow, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetSwallowLeft", &NativeGetSwallowLeft, std::nullopt, false);
		vm->BindNativeMethod(kScript, "DescribeSwallow", &NativeDescribeSwallow, std::nullopt, false);

		REX::INFO("[VmBridge] registered ship-weapon, organ, aether, compiler, hull, vent, void-squid, armor, and shield natives.");
	}

	static bool DispatchShipRequest(const char* function, RE::TESObjectREFR* ship, int token)
	{
		return DispatchBridgeCall(function, [&](auto& args) {
			RE::BSScript::Variable hunter, key;
			RE::BSScript::PackVariable(hunter, ship);
			RE::BSScript::PackVariable(key, token);
			args.push_back(hunter);
			args.push_back(key);
			return true;
		});
	}

	RE::TESObjectREFR* PilotFocus(RE::TESObjectREFR* ship)
	{
		std::uint32_t id = 0;
		{
			std::scoped_lock lock(seatLock);
			if (ship && seatShip == ship->GetFormID()) id = focusId;
		}
		return id ? RE::TESForm::LookupByID<RE::TESObjectREFR>(id) : nullptr;
	}

	void DeliverEggs()
	{
		DispatchBridgeCall("Deliver", [](auto&){return true;}, "arc_unityegg");
	}

	bool PilotHud(RE::TESObjectREFR* ship, const char* data)
	{
		int sequence;
		{
			std::scoped_lock lock(seatLock);
			const auto id = ship ? ship->GetFormID() : 0u;
			if (id != seatShip) focusId = 0;
			seatShip = id;
			seatSequence = (seatSequence % 1000000000) + 1;
			sequence = seatSequence;
		}
		return DispatchBridgeCall("Display", [&](auto& args) {
			RE::BSScript::Variable vessel, payload, ticket;
			RE::BSScript::PackVariable(vessel, ship);
			RE::BSScript::PackVariable(payload, RE::BSFixedString{ data });
			RE::BSScript::PackVariable(ticket, sequence);
			args.push_back(vessel);
			args.push_back(payload);
			args.push_back(ticket);
			return true;
		}, kAnimal);
	}

	bool WasteHud(const char* text)
	{
		return DispatchBridgeCall("WasteHud", [&](auto& args) {
			RE::BSScript::Variable message;
			RE::BSScript::PackVariable(message, RE::BSFixedString{ text });
			args.push_back(message);
			return true;
		});
	}

	bool CheckWaste(RE::TESObjectREFR* ship, int ticket)
	{
		return DispatchShipRequest("CheckWaste", ship, ticket);
	}

	bool Graze(RE::TESObjectREFR* ship, int token)
	{
		return DispatchShipRequest("WhaleGraze", ship, token);
	}

	bool Feed(RE::TESObjectREFR* ship, RE::TESObjectREFR* target, bool recover, bool request)
	{
		return DispatchBridgeCall(request || !target ? "RequestFeed" : "FinishFeed", [&](auto& args) {
			RE::BSScript::Variable hunter, prey, capture;
			RE::BSScript::PackVariable(hunter, ship);
			RE::BSScript::PackVariable(prey, target);
			RE::BSScript::PackVariable(capture, recover);
			args.push_back(hunter);
			args.push_back(prey);
			args.push_back(capture);
			return true;
		});
	}

	bool CastShipPower(RE::Actor* a_caster, RE::SpellItem* a_spell, RE::TESObjectREFR* a_target)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		return DispatchBridgeCall("CastShipPower", [&](RE::BSScrapArray<RE::BSScript::Variable>& a_args) {
			RE::BSScript::Variable casterVar;
			RE::BSScript::Variable spellVar;
			RE::BSScript::Variable targetVar;
			RE::BSScript::PackVariable(casterVar, a_caster);
			RE::BSScript::PackVariable(spellVar, a_spell);
			RE::BSScript::PackVariable(targetVar, a_target);
			a_args.push_back(casterVar);
			a_args.push_back(spellVar);
			a_args.push_back(targetVar);
			return true;
		});
	}
}
