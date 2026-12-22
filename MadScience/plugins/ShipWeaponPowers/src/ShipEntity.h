#pragma once

#include "MutationPool.h"
#include "Organs.h"
#include "PowerTypes.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace RE
{
	class TESObjectREFR;
	class TESForm;
}

namespace SWP::ShipEntity
{
	struct Snapshot
	{
		float                                         instability{ 0.0f };
		float                                         pulse{ 0.0f };      // 0..1 phase
		float                                         pulseHz{ 1.15f };
		float                                         pressure{ 0.55f };  // lungs
		float                                         thrust{ 1.0f };
		float                                         signature{ 1.0f };  // louder at high pressure
		float                                         hullPercent{ 1.0f };
		bool                                          overloaded{ false };
		bool                                          mutating{ false };
		int                                           level{ 1 };
		int                                           rank{ 1 };
		float                                         xp{ 0.0f };
		float                                         xpNeed{ 120.0f };
		float                                         xpTotal{ 0.0f };
		float                                         aether{ 0.0f };
		float                                         aetherMax{ 100.0f };
		float                                         aetherRegen{ 0.0f };
		std::uint32_t                                 hexIndex{ 12 };
		float                                         hexCooldown{ 0.0f };
		WeaponClass                                   weaponClass{ WeaponClass::BoltEmitter };
		std::array<OrganState, kOrganCount>           organs{};
		std::array<ArmorPlate, kArmorPlateCount>      armor{};
		float                                         hullIntegrity{ 1.0f };
		float                                         armorSpillFrac{ 0.0f };
		float                                         shieldPercent{ 1.0f };
		bool                                          shieldFlickering{ false };
		bool                                          shieldOverloaded{ false };
		bool                                          shieldMutating{ false };
		std::string                                   familyId;
		std::string                                   familyLine;
		int                                           eggStock{ 0 };
		int                                           eggCapacity{ 0 };
		float                                         hullScale{ 1.0f };
		bool                                          adaptiveSize{ false };
		std::uint64_t                                 wildTissue{ 0 };
		std::string                                   chamberId;
		std::uint32_t                                 fireMods{ 0 };
		std::string secondary;
		float secondaryCooldown{ 0.0f };
		int mutationLoad{ 0 };
		std::string                                   shieldId;
		MutationPool::BodyKit                         bodyKit{ MutationPool::BodyKit::None };
		bool                                          dyingStarOn{ false };
		bool                                          maelstromOn{ false };
		bool                                          swallowing{ false };
		float                                         swallowLeft{ 0.0f };
		int                                           spineCount{ 0 };
		std::vector<int>                              mutations;
		std::vector<int>                              poolOffer;
		int                                           poolPicked{ -1 };
	};

	void Install();
	void Update(float a_seconds);
	void Clear();
	void Flush(bool syncEggs = true);
	std::vector<std::string> UnityEgg(int action, RE::TESObjectREFR* ship, int preset,
		const std::vector<std::string>& fields, RE::TESForm* leveled=nullptr);
	void InstallEggHulls();
	std::vector<int> StorageStep(RE::TESObjectREFR* ship,std::string_view token,
		RE::TESObjectREFR* destination,bool empty,bool fallback);
	void RegisterLockers(RE::TESObjectREFR* ship,const std::vector<RE::TESObjectREFR*>& refs);
	RE::TESForm* HatchBase(std::string_view token);
	RE::TESForm* OriginalHull(RE::TESForm* form);
	void Restore();

	// Bind (or create) a living hull for this ship REFR. Null if not biometal
	// and a_force is false.
	[[nodiscard]] bool Bind(RE::TESObjectREFR* a_ship, bool a_force = false);

	[[nodiscard]] ShotCompile CompileShot(
		RE::TESObjectREFR*  a_ship,
		const WeaponBinding& a_binding,
		const PowerParams&  a_params);

	void CommitShot(RE::TESObjectREFR* a_ship, const ShotCompile& a_shot);

	void NotifyHull(RE::TESObjectREFR* a_ship, float a_hullPercent);
    void BioImpact(RE::TESObjectREFR* target,float damage,float shieldFactor);
	void LeechToHull(RE::TESObjectREFR* a_ship, float a_amount);

	void SetLungPressure(RE::TESObjectREFR* a_ship, float a_pressure);
	void SetOrganMaterial(RE::TESObjectREFR* a_ship, OrganId a_id, HullMaterial a_mat);
	void SetOrganCorruption(RE::TESObjectREFR* a_ship, OrganId a_id, Corruption a_kind);

	[[nodiscard]] Snapshot Get(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float    Instability(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float    Thrust(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float    Pulse(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float    LungPressure(RE::TESObjectREFR* a_ship);
	[[nodiscard]] std::string DescribeOrgan(RE::TESObjectREFR* a_ship, OrganId a_id);
	[[nodiscard]] std::string DescribeShip(RE::TESObjectREFR* a_ship);
	[[nodiscard]] int      OrganCorruption(RE::TESObjectREFR* a_ship, OrganId a_id);
	[[nodiscard]] float    OrganHealth(RE::TESObjectREFR* a_ship, OrganId a_id);
	[[nodiscard]] float    OrganLoad(RE::TESObjectREFR* a_ship, OrganId a_id);
	[[nodiscard]] float    Signature(RE::TESObjectREFR* a_ship);
	[[nodiscard]] bool     IsOverloaded(RE::TESObjectREFR* a_ship);
	[[nodiscard]] bool     IsMutating(RE::TESObjectREFR* a_ship);
	[[nodiscard]] int      Level(RE::TESObjectREFR* a_ship);
	[[nodiscard]] int      Rank(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float    Xp(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float    XpNeed(RE::TESObjectREFR* a_ship);
	std::vector<float>     BondState(RE::TESObjectREFR* ship, int action);
	bool                   GrantGrowth(RE::TESObjectREFR* a_ship, float a_xp);
	bool                   PulseKick(RE::TESObjectREFR* a_ship);

	[[nodiscard]] float    GetAether(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float    GetAetherMax(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float    GetAetherRegen(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float    GetAetherFill(RE::TESObjectREFR* a_ship);
	bool                   GrantAether(RE::TESObjectREFR* a_ship, float a_amount);
	// First brood-rocket assemble: spend hop/rift Aether so the wing costs a
	// warp pulse, not a free Device stack.
	bool                   WarpDrain(RE::TESObjectREFR* a_ship);

	[[nodiscard]] std::string GetHullFamily(RE::TESObjectREFR* a_ship);
	bool                       SetHullFamily(RE::TESObjectREFR* a_ship, std::string_view a_id);
	[[nodiscard]] int          GetEggStock(RE::TESObjectREFR* a_ship);
	[[nodiscard]] int          GetEggCapacity(RE::TESObjectREFR* a_ship);

	[[nodiscard]] float        GetHullIntegrity(RE::TESObjectREFR* a_ship);
	[[nodiscard]] int          GetArmorPlateCount(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float        GetArmorPlateHealth(RE::TESObjectREFR* a_ship, int a_plate);
	[[nodiscard]] std::string  GetArmorPlateMaterial(RE::TESObjectREFR* a_ship, int a_plate);
	[[nodiscard]] std::string  DescribeArmor(RE::TESObjectREFR* a_ship);

	[[nodiscard]] float        GetShield(RE::TESObjectREFR* a_ship);
	[[nodiscard]] bool         IsShieldFlickering(RE::TESObjectREFR* a_ship);
	[[nodiscard]] bool         IsShieldOverloaded(RE::TESObjectREFR* a_ship);
	[[nodiscard]] std::string  DescribeShield(RE::TESObjectREFR* a_ship);
	[[nodiscard]] std::string  DescribeMutation(RE::TESObjectREFR* a_ship);
	bool                       ApplyMutagen(RE::TESObjectREFR* a_ship, int a_mutagenId);
	[[nodiscard]] std::string  DescribePool(RE::TESObjectREFR* a_ship);
	bool                       PickPoolOffer(RE::TESObjectREFR* a_ship, int a_index);
	[[nodiscard]] int          GetMutationLoad(RE::TESObjectREFR* a_ship);
	[[nodiscard]] int          GetMutationCapacity(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float        GetHullScale(RE::TESObjectREFR* a_ship);
	bool                       SetHullScale(RE::TESObjectREFR* a_ship, float a_scale);
	bool                       PulseHullScale(RE::TESObjectREFR* a_ship, float a_mul, float a_seconds);
	[[nodiscard]] int          GetWeaponSlots(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float        GetWeaponXp(RE::TESObjectREFR* a_ship);
	void WasteContacts(RE::TESObjectREFR* ship, int ticket, const std::vector<RE::TESObjectREFR*>& hostiles);
	bool Grazing(RE::TESObjectREFR* ship, int token, int units);
	bool FeedStage(RE::TESObjectREFR* ship, RE::TESObjectREFR* target, int stage, bool recover);
	bool                       SwallowPrey(RE::TESObjectREFR* a_ship, RE::TESObjectREFR* a_target);
	[[nodiscard]] bool         HasSwallow(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float        GetSwallowLeft(RE::TESObjectREFR* a_ship);
	[[nodiscard]] std::string  DescribeSwallow(RE::TESObjectREFR* a_ship);

	enum class KitEdit { Chamber, Shield, Install, Remove, Secondary };
	bool EditKit(RE::TESObjectREFR* ship, KitEdit edit, std::string_view id);
	std::string DescribeDrift(RE::TESObjectREFR* ship);
	std::string ReserveSecondary(RE::TESObjectREFR* ship);
	void FinishSecondary(RE::TESObjectREFR* ship, bool deployed);
	bool                       EquipLivingOption(RE::TESObjectREFR* a_ship, std::string_view a_id);

	[[nodiscard]] std::int32_t GetWeaponClass(RE::TESObjectREFR* a_ship);
	[[nodiscard]] std::string  DescribeWeapon(RE::TESObjectREFR* a_ship);
	[[nodiscard]] std::int32_t GetHexIndex(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float        GetHexOffsetX(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float        GetHexOffsetY(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float        GetHexCooldown(RE::TESObjectREFR* a_ship);
	bool                       SetHexIndex(RE::TESObjectREFR* a_ship, std::int32_t a_index);

	bool                       VentBloom(RE::TESObjectREFR* a_ship);
	bool                       VentRift(RE::TESObjectREFR* a_ship);
	[[nodiscard]] bool         ShouldVent(RE::TESObjectREFR* a_ship);
	[[nodiscard]] float        GetVentCooldown(RE::TESObjectREFR* a_ship);
	[[nodiscard]] std::string  PreviewWeapon(RE::TESObjectREFR* a_ship, std::string_view a_editorID);

	// Combat hunt: damage on a hostile hull, capture by sitting their seat,
	// destroy, or keep the captain off. `NoteHostile` registers a fire target.
	void NoteHostile(RE::TESObjectREFR* a_ourShip, RE::TESObjectREFR* a_target);
}
