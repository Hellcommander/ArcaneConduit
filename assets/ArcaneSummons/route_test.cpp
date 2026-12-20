#include "../../../ArcaneConduit/MadScience/plugins/ArcaneConduit/src/SummonActors.h"
#include <cassert>
#include "../../../ArcaneConduit/MadScience/plugins/ArcaneConduit/src/SummonMotion.h"
struct P {
    float x,y;
    float Dot(P b) const {return x*b.x+y*b.y;}
    float SqrLength() const {return Dot(*this);}
    P operator-(P b) const {return {x-b.x,y-b.y};}
};
using namespace ARC::SummonActors;
int main(){
    assert(std::string_view(Find("Arc_Spell_FluxCallDrake")->companionNPC)=="Arc_NPC_FluxEmberDrake");
    assert(std::string_view(Find("Arc_Spell_FluxSummonBear")->companionNPC)=="Arc_NPC_FluxGrizzlyBear");
    assert(std::string_view(Find("Arc_Spell_FluxSummonWolf")->companionNPC)=="Arc_NPC_FluxSilverWolf");
    static_assert(PackSize("Arc_Spell_FluxSummonWolf",1)==2);
    static_assert(PackSize("Arc_Spell_FluxSummonFamiliar",4)==1);
    static_assert(PackSize("Arc_Spell_FluxSummonBear",3)==3);
    static_assert(FamiliarPower(true,8)==1.1f && FamiliarPower(false,1)==1.f && FamiliarPower(true,8.01f)==1.f);
    assert(std::string_view(Find("Arc_Spell_FluxSummonFamiliar")->companionNPC)=="Arc_NPC_FluxFamiliar");
    static_assert(OrderFor("Arc_Spell_FluxGolemOverdrive")==Order::Overdrive);
    static_assert(OrderFor("Arc_Spell_FluxReinforceGolem")==Order::Reinforce);
    static_assert(OrderFor("Arc_Spell_FluxGolemSelfDestruct")==Order::Detonate);
    static_assert(OrderFor("Arc_Spell_FluxTransferConsciousness")==Order::Transfer);
    static_assert(OrderFor("Arc_Spell_FluxGolemSelfDestructExtra")==Order::None);
    for (auto key : {"GolemOverdrive","GolemSelfDestruct","ReinforceGolem","TransferConsciousness"})
        for (auto body : bodies) assert(body.name!=key);
    int constructs=0;
    for (auto body : bodies) if (IsConstruct(body.name)) ++constructs;
    assert(constructs==8 && !IsConstruct("ScannerDrone") && !IsConstruct("DreamGuardian"));
    Orders order{};
    assert(!order.Eligible(12,12,1,1));
    order.construct=true;
    assert(order.Eligible(12,12,1,24) && !order.Eligible(12,13,1,1));
    assert(!order.Eligible(12,12,0,1) && !order.Eligible(12,12,1,24.01f));
    order.drive=order.armor=6.f;
    order.link=8.f;
    order.Tick(6.f);
    assert(order.link==2 && order.drive==0 && order.armor==0);
    order.Tick(3.f);
    assert(order.link==0);
    static_assert(WispType("SummonLightWisp")==Wisp::None);
    static_assert(Phase(Wisp::Prism,0)==Wisp::Fire && Phase(Wisp::Prism,1)==Wisp::Storm);
    static_assert(Phase(Wisp::Prism,2)==Wisp::Shadow && Phase(Wisp::Prism,3)==Wisp::Fire);
    static_assert(Phase(Wisp::Elite,2)==Wisp::Elite);
    static_assert(WispType("ScannerDrone")==Wisp::Scanner);
    static_assert(WispType("HolographicDecoy")==Wisp::Decoy);
    using namespace ARC::SummonMotion;
    assert(ClosestFraction(P{20,0},P{10,0},P{25,0})==.5f);
    assert(ClosestFraction(P{20,0},P{10,0},P{31,0})==1.f);
    assert(ClosestFraction(P{20,0},P{10,0},P{11,0})==0.f);
    assert(ClosestFraction(P{20,0},P{0,0},P{20,0})==0.f);
    assert(BoltRadius(.43f,false)==1.f && BoltRadius(.43f,true)==1.2f);
    for (auto spell : {"Arc_Spell_FluxStoneGolem","Arc_Spell_FluxSummonStoneWarrior"}) {
        auto b=Find(spell);
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxStoneGolem");
        assert(std::string_view(b->npc)=="Arc_NPC_MagitechMechBiped" && b->scale==.70f);
    }
    for (auto spell : {"Arc_Spell_FluxForgeIronSentinel","Arc_Spell_FluxIronThrall","Arc_Spell_FluxSummonClayGolem"}) {
        auto b=Find(spell);
        bool clay=std::string_view(spell).ends_with("ClayGolem");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)==(clay?"Arc_NPC_FluxClayGolem":"Arc_NPC_FluxIronGolem"));
        assert(std::string_view(b->npc)=="Arc_NPC_MagitechMechBiped" && b->scale==.70f);
    }
    for (auto spell : {"Arc_Spell_FluxAwakenTree","Arc_Spell_FluxSummonTreant"}) {
        auto b=Find(spell);
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxTreant");
        assert(std::string_view(b->npc)=="Arc_NPC_MycohydraStrider" && b->scale==.78f);
    }
    {
        auto b=Find("Arc_Spell_FluxAnimatedConstruct");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxAnimatedConstruct");
        assert(b->companionScale==1.f && std::string_view(b->npc)=="Arc_NPC_MagitechMechBiped" && b->scale==.70f);
        assert(!Find("Arc_Spell_FluxAnimatedConstructExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxSummonDeathKnight");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxDeathKnight");
        assert(b->companionScale==1.f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.92f);
        assert(!Find("Arc_Spell_FluxSummonDeathKnightExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxRaiseSkeleton");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxSkeletonWarrior");
        assert(b->companionScale==.85f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.68f);
        assert(!Find("Arc_Spell_FluxRaiseSkeletonExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxSummonSkeleton");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxSkeletonWarrior");
        assert(b->companionScale==.85f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.68f);
        assert(!Find("Arc_Spell_FluxSummonSkeletonExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxSkeletonWarrior");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxSkeletonWarrior");
        assert(b->companionScale==.92f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.68f);
        assert(!Find("Arc_Spell_FluxSkeletonWarriorExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxCrystalSkeleton");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxCrystalSkeleton");
        assert(b->companionScale==.90f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.68f);
        assert(!Find("Arc_Spell_FluxCrystalSkeletonExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxAnimateDead");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxGhoul");
        assert(b->companionScale==.85f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.68f);
        assert(!Find("Arc_Spell_FluxAnimateDeadExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxRaiseGhoul");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxGhoul");
        assert(b->companionScale==.90f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.68f);
        assert(!Find("Arc_Spell_FluxRaiseGhoulExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxSummonLesserDemon");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxLesserDemon");
        assert(b->companionScale==.78f && std::string_view(b->npc)=="Arc_NPC_MycohydraStrider" && b->scale==.62f);
        assert(!Find("Arc_Spell_FluxSummonLesserDemonExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxCallBoneGolem");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxBoneGolem");
        assert(b->companionScale==1.f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.92f);
        assert(!Find("Arc_Spell_FluxCallBoneGolemExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxBoneSpecterGolem");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxBoneSpecterGolem");
        assert(b->companionScale==.94f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.92f);
        assert(!Find("Arc_Spell_FluxBoneSpecterGolemExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxDreamGuardian");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxDreamGuardian");
        assert(b->companionScale==1.f && std::string_view(b->npc)=="Arc_NPC_MagitechMechShardwright" && b->scale==.63f);
        assert(!Find("Arc_Spell_FluxDreamGuardianExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxShadowWraith");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxShadowWraith");
        assert(b->companionScale==.9f && std::string_view(b->npc)=="Arc_NPC_HydromeycelMistCrawler" && b->scale==.62f);
        assert(!Find("Arc_Spell_FluxShadowWraithExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxBindWraith");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxShadowWraith");
        assert(b->companionScale==.85f && std::string_view(b->npc)=="Arc_NPC_HydromeycelMistCrawler" && b->scale==.62f);
        assert(!Find("Arc_Spell_FluxBindWraithExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxSummonWraith");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxShadowWraith");
        assert(b->companionScale==.95f && std::string_view(b->npc)=="Arc_NPC_HydromeycelMistCrawler" && b->scale==.62f);
        assert(!Find("Arc_Spell_FluxSummonWraithExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxStoneWraith");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxStoneWraith");
        assert(b->companionScale==.96f && std::string_view(b->npc)=="Arc_NPC_HydromeycelMistCrawler" && b->scale==.62f);
        assert(!Find("Arc_Spell_FluxStoneWraithExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxBloodThrall");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxBloodThrall");
        assert(b->companionScale==.92f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.74f);
        assert(!Find("Arc_Spell_FluxBloodThrallExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxSummonBloodServant");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxBloodThrall");
        assert(b->companionScale==.84f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.74f);
        assert(!Find("Arc_Spell_FluxSummonBloodServantExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxSummonElemental");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxFireElemental");
        assert(b->companionScale==1.f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==1.f);
        assert(!Find("Arc_Spell_FluxSummonElementalExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxSpiritGuide");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxSpiritGuide");
        assert(b->companionScale==.82f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==1.f);
        assert(!Find("Arc_Spell_FluxSpiritGuideExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxSpiritCall");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxEchoSpirit");
        assert(b->companionScale==.93f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==1.f);
        assert(!Find("Arc_Spell_FluxSpiritCallExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxSummonFireWisp");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxFireWisp");
        assert(b->companionScale==.81f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_FluxSummonFireWispExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxSummonStormWisp");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxStormWisp");
        assert(b->companionScale==.84f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_FluxSummonStormWispExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxSummonShadowWisp");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxShadowWisp");
        assert(b->companionScale==.80f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_FluxSummonShadowWispExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxSummonPrismaticWisp");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxPrismaticWisp");
        assert(b->companionScale==.94f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_FluxSummonPrismaticWispExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxWispScout");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxScoutWisp");
        assert(b->companionScale==.68f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_FluxWispScoutExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxEliteWispScout");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxEliteScoutWisp");
        assert(b->companionScale==.85f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_FluxEliteWispScoutExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxScannerDrone");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxScannerDrone");
        assert(b->companionScale==.92f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_FluxScannerDroneExtra"));
    }
    {
        auto b=Find("Arc_Spell_FluxHolographicDecoy");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_FluxHolographicDecoy");
        assert(b->companionScale==.83f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_FluxHolographicDecoyExtra"));
    }
    assert(!Find("Arc_Spell_FluxDeployTurret"));
    assert(!Find("Arc_Spell_FluxStoneGolemSuffix"));
    auto a=live.Open(),b=live.Open();
    assert(a!=b && live.Command(a,13,true)==0 && live.Command(b,14,true)==0);
    live.Target(a,41);
    assert(live.Command(a,13,false)==41 && live.Command(b,14,false)==0);
    live.Close(a);
    assert(live.Command(a,13,false)==-1 && live.Actor(b)==14);
    live.Clear();
}
