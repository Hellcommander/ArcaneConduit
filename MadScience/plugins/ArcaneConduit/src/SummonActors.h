#pragma once
#include <cstdint>
#include <mutex>
#include <string_view>
#include <unordered_map>

namespace ARC::SummonActors
{
	struct Body {
		std::string_view name;
		const char* npc;
		float scale;
		const char* companionNPC{ nullptr };
		float companionScale{ 1.f };
	};
	// Only races with installed skinned bodies and clip sets. Exact keys keep
	// similar spell names (especially Deploy Turret) out of actor dispatch.
	enum class Wisp { None, Fire, Storm, Shadow, Prism, Scout, Elite, Scanner, Decoy };
	constexpr Wisp WispType(std::string_view key)
	{
		if (key=="SummonFireWisp") return Wisp::Fire;
		if (key=="SummonStormWisp") return Wisp::Storm;
		// The original storm wisp (dragonfly rig), kept as its own summon when Storm Wisp became the Lightning Wisp.
		if (key=="SummonLightningChargedDragonfly") return Wisp::Storm;
		if (key=="SummonShadowWisp") return Wisp::Shadow;
		if (key=="SummonPrismaticWisp") return Wisp::Prism;
		if (key=="ScannerDrone") return Wisp::Scanner;
		if (key=="HolographicDecoy") return Wisp::Decoy;
		if (key=="WispScout") return Wisp::Scout;
		if (key=="EliteWispScout") return Wisp::Elite;
		return Wisp::None;
	}
	constexpr Wisp Phase(Wisp kind, unsigned pulse)
	{
		if (kind!=Wisp::Prism) return kind;
		return pulse%3==0 ? Wisp::Fire : pulse%3==1 ? Wisp::Storm : Wisp::Shadow;
	}
	enum class Order { None, Overdrive, Detonate, Reinforce, Transfer };
	constexpr Order OrderFor(std::string_view id)
	{
		if (id=="Arc_Spell_ElinGolemOverdrive") return Order::Overdrive;
		if (id=="Arc_Spell_ElinGolemSelfDestruct") return Order::Detonate;
		if (id=="Arc_Spell_ElinReinforceGolem") return Order::Reinforce;
		if (id=="Arc_Spell_ElinTransferConsciousness") return Order::Transfer;
		return Order::None;
	}
	constexpr bool IsConstruct(std::string_view key)
	{
		return key=="AnimatedConstruct" || key=="ForgeIronSentinel" || key=="IronThrall" ||
			key=="SummonStoneWarrior" || key=="StoneGolem" || key=="SummonClayGolem" ||
			key=="BoneSpecterGolem" || key=="CallBoneGolem" || key=="SummonGraniteGolem";
	}
	struct Orders {
		bool construct{};
		float drive{}, armor{}, link{};
		void Tick(float dt) {
			for (auto* timer : { &drive, &armor, &link }) *timer = *timer > dt ? *timer-dt : 0.f;
		}
		bool Eligible(std::uint32_t caster, std::uint32_t owner, float life, float distance) const {
			return construct && owner && caster==owner && life>0.f && distance<=24.f;
		}
	};
	constexpr unsigned PackSize(std::string_view id, unsigned requested)
	{
		if (id=="Arc_Spell_ElinSummonWolf") return 2;
		if (id=="Arc_Spell_ElinSummonFamiliar") return 1;
		return requested;
	}
	constexpr float FamiliarPower(bool living, float distance)
	{
		return living && distance<=8.f ? 1.10f : 1.f;
	}
	inline constexpr Body bodies[] = {
		{ "SummonWolf", "Arc_NPC_ThornquillRat", 1.1f, "Arc_NPC_ElinSilverWolf", .38f },
		{ "SummonBear", "Arc_NPC_BurrowbackIronfeeder", 1.05f, "Arc_NPC_ElinGrizzlyBear", .54f },
		{ "SummonFamiliar", "Arc_NPC_ThornquillRat", .62f, "Arc_NPC_ElinFamiliar", .68f },
		{ "SummonTreant", "Arc_NPC_MycohydraStrider", .78f, "Arc_NPC_ElinTreant", .55f },   // Frost Ent mesh since 2026-12-14 (5.5 m model)
		{ "AwakenTree", "Arc_NPC_MycohydraStrider", .78f, "Arc_NPC_ElinFireEnt", .62f },     // Fire Ent (4.9 m model)
		{ "CallDrake", "Arc_NPC_MycohydraStrider", .62f, "Arc_NPC_ElinEmberDrake", .58f },
		{ "SummonLesserDemon", "Arc_NPC_MycohydraStrider", .62f, "Arc_NPC_ElinLesserDemon", .78f },
		{ "AnimateDead", "Arc_NPC_BoneGardenReclaimer", .68f, "Arc_NPC_ElinGhoul", .85f },
		{ "RaiseGhoul", "Arc_NPC_BoneGardenReclaimer", .68f, "Arc_NPC_ElinGhoul", .90f },
		{ "RaiseSkeleton", "Arc_NPC_BoneGardenReclaimer", .68f, "Arc_NPC_ElinSkeletonWarrior", .85f },
		{ "SkeletonWarrior", "Arc_NPC_BoneGardenReclaimer", .68f, "Arc_NPC_ElinSkeletonWarrior", .92f },
		{ "SummonSkeleton", "Arc_NPC_BoneGardenReclaimer", .68f, "Arc_NPC_ElinSkeletonWarrior", .85f },
		{ "CrystalSkeleton", "Arc_NPC_BoneGardenReclaimer", .68f, "Arc_NPC_ElinCrystalSkeleton", .90f },
		{ "BoneSpecterGolem", "Arc_NPC_BoneGardenReclaimer", .92f, "Arc_NPC_ElinBoneSpecterGolem", .94f },
		{ "CallBoneGolem", "Arc_NPC_BoneGardenReclaimer", .92f, "Arc_NPC_ElinBoneGolem", 1.f },
		{ "SummonDeathKnight", "Arc_NPC_BoneGardenReclaimer", .92f, "Arc_NPC_ElinDeathKnight", 1.f },
		{ "AnimatedConstruct", "Arc_NPC_MagitechMechBiped", .70f, "Arc_NPC_ElinAnimatedConstruct", 1.f },
		{ "ForgeIronSentinel", "Arc_NPC_MagitechMechBiped", .70f, "Arc_NPC_ElinIronGolem", 1.f },
		{ "IronThrall", "Arc_NPC_MagitechMechBiped", .70f, "Arc_NPC_ElinIronGolem", 1.f },
		{ "SummonStoneWarrior", "Arc_NPC_MagitechMechBiped", .70f, "Arc_NPC_ElinStoneGolem", .92f },
		{ "StoneGolem", "Arc_NPC_MagitechMechBiped", .70f, "Arc_NPC_ElinStoneGolem", 1.f },
		{ "SummonClayGolem", "Arc_NPC_MagitechMechBiped", .70f, "Arc_NPC_ElinClayGolem", .88f },
		{ "SummonGraniteGolem", "Arc_NPC_MagitechMechBiped", .70f, "Arc_NPC_ElinGraniteGolem", .70f },  // 3.1 m model
		{ "DreamGuardian", "Arc_NPC_MagitechMechShardwright", .63f, "Arc_NPC_ElinDreamGuardian", 1.f },
		{ "EliteWispScout", "Arc_NPC_FogWispSporeling", .74f, "Arc_NPC_ElinEliteScoutWisp", .85f },
		{ "WispScout", "Arc_NPC_FogWispSporeling", .74f, "Arc_NPC_ElinScoutWisp", .68f },
		{ "ScannerDrone", "Arc_NPC_FogWispSporeling", .74f, "Arc_NPC_ElinScannerDrone", .92f },
		{ "HolographicDecoy", "Arc_NPC_FogWispSporeling", .74f, "Arc_NPC_ElinHolographicDecoy", .83f },
		{ "SummonFireWisp", "Arc_NPC_FogWispSporeling", .74f, "Arc_NPC_ElinFireWisp", .81f },
		{ "SummonPrismaticWisp", "Arc_NPC_FogWispSporeling", .74f, "Arc_NPC_ElinPrismaticWisp", .94f },
		// Arc_NPC_ElinStormWisp is the Lightning Wisp since 2026-12-14 (2.4 m model, scaled to about 1.1 m).
		{ "SummonStormWisp", "Arc_NPC_FogWispSporeling", .74f, "Arc_NPC_ElinStormWisp", .45f },
		{ "SummonLightningChargedDragonfly", "Arc_NPC_FogWispSporeling", .74f, "Arc_NPC_ElinLightningChargedDragonfly", .84f },
		{ "SummonShadowWisp", "Arc_NPC_FogWispSporeling", .74f, "Arc_NPC_ElinShadowWisp", .80f },
		{ "SpiritCall", "Arc_NPC_FogWispSporeling", 1.0f, "Arc_NPC_ElinEchoSpirit", .93f },
		{ "SpiritGuide", "Arc_NPC_FogWispSporeling", 1.0f, "Arc_NPC_ElinSpiritGuide", .82f },
		{ "SummonElemental", "Arc_NPC_FogWispSporeling", 1.0f, "Arc_NPC_ElinFireElemental", .75f },  // own 3.7 m rig since 2026-12-14
		{ "ShadowWraith", "Arc_NPC_HydromeycelMistCrawler", .62f, "Arc_NPC_ElinShadowWraith", .9f },
		{ "StoneWraith", "Arc_NPC_HydromeycelMistCrawler", .62f, "Arc_NPC_ElinStoneWraith", .96f },
		{ "BindWraith", "Arc_NPC_HydromeycelMistCrawler", .62f, "Arc_NPC_ElinShadowWraith", .85f },
		{ "SummonWraith", "Arc_NPC_HydromeycelMistCrawler", .62f, "Arc_NPC_ElinShadowWraith", .95f },
		{ "BloodThrall", "Arc_NPC_BoneGardenReclaimer", .74f, "Arc_NPC_ElinBloodThrall", .92f },
		{ "SummonBloodServant", "Arc_NPC_BoneGardenReclaimer", .74f, "Arc_NPC_ElinBloodThrall", .84f },
	};
	constexpr const Body* Find(std::string_view id)
	{
		constexpr std::string_view prefix = "Arc_Spell_Elin";
		if (id.starts_with(prefix)) {
			id.remove_prefix(prefix.size());
			for (const auto& body : bodies) if (body.name == id) return &body;
		}
		return nullptr;
	}

	// VM callbacks never touch the live spell vector. Tokens are not recycled
	// on load, and late callbacks cannot adopt an already-claimed summon.
	// Dynamic storage (ChatGPT "DynamicSlots", 2026-12-14): the ticket table grows with the summons in play.
	// It used to refuse a ninth live summon; the gameplay limit is [Elin] uMaxLive (Config::ElinMaxLive),
	// checked where summons are cast. kRunaway only stops a leak from growing without bound.
	// base: the tame level copy the actor is switched to when it binds (0 = keep the placed record).
	struct Slot { std::uint32_t actor{}, enemy{}, base{}; };
	class Registry {
		std::mutex lock;
		std::unordered_map<std::int32_t, Slot> slots;
		std::uint32_t next{};
	public:
		std::int32_t Open()
		{
			std::scoped_lock guard(lock);
			constexpr std::size_t kRunaway = 4096;
			if (slots.size() >= kRunaway) return 0;
			do { next = next % 0x7fffffff + 1; } while (slots.contains(next));
			slots.emplace(next, Slot{});
			return static_cast<std::int32_t>(next);
		}
		std::int32_t Command(std::int32_t token, std::uint32_t actor, bool bind)
		{
			std::scoped_lock guard(lock);
			auto it = slots.find(token);
			if (!actor || it == slots.end()) return -1;
			auto& s = it->second;
			if (bind && !s.actor) s.actor = actor;
			return s.actor == actor ? static_cast<std::int32_t>(s.enemy) : -1;
		}
		std::uint32_t Actor(std::int32_t token)
		{
			std::scoped_lock guard(lock);
			auto it=slots.find(token);
			return it==slots.end() ? 0 : it->second.actor;
		}
		void SetBase(std::int32_t token, std::uint32_t id)
		{
			std::scoped_lock guard(lock);
			if (auto it=slots.find(token); it!=slots.end()) it->second.base=id;
		}
		std::uint32_t Base(std::int32_t token)
		{
			std::scoped_lock guard(lock);
			auto it=slots.find(token);
			return it==slots.end() ? 0 : it->second.base;
		}
		void Target(std::int32_t token, std::uint32_t id)
		{
			std::scoped_lock guard(lock);
			if (auto it=slots.find(token); it!=slots.end()) it->second.enemy=id;
		}
		void Close(std::int32_t token)
		{
			std::scoped_lock guard(lock);
			slots.erase(token);
		}
		void Clear()
		{
			std::scoped_lock guard(lock);
			slots.clear();
		}
	};
	inline Registry live;
}
