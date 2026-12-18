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
    assert(std::string_view(Find("Arc_Spell_ElinCallDrake")->companionNPC)=="Arc_NPC_ElinEmberDrake");
    assert(std::string_view(Find("Arc_Spell_ElinSummonBear")->companionNPC)=="Arc_NPC_ElinGrizzlyBear");
    assert(std::string_view(Find("Arc_Spell_ElinSummonWolf")->companionNPC)=="Arc_NPC_ElinSilverWolf");
    static_assert(PackSize("Arc_Spell_ElinSummonWolf",1)==2);
    static_assert(PackSize("Arc_Spell_ElinSummonFamiliar",4)==1);
    static_assert(PackSize("Arc_Spell_ElinSummonBear",3)==3);
    static_assert(FamiliarPower(true,8)==1.1f && FamiliarPower(false,1)==1.f && FamiliarPower(true,8.01f)==1.f);
    assert(std::string_view(Find("Arc_Spell_ElinSummonFamiliar")->companionNPC)=="Arc_NPC_ElinFamiliar");
    static_assert(OrderFor("Arc_Spell_ElinGolemOverdrive")==Order::Overdrive);
    static_assert(OrderFor("Arc_Spell_ElinReinforceGolem")==Order::Reinforce);
    static_assert(OrderFor("Arc_Spell_ElinGolemSelfDestruct")==Order::Detonate);
    static_assert(OrderFor("Arc_Spell_ElinTransferConsciousness")==Order::Transfer);
    static_assert(OrderFor("Arc_Spell_ElinGolemSelfDestructExtra")==Order::None);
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
    for (auto spell : {"Arc_Spell_ElinStoneGolem","Arc_Spell_ElinSummonStoneWarrior"}) {
        auto b=Find(spell);
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinStoneGolem");
        assert(std::string_view(b->npc)=="Arc_NPC_MagitechMechBiped" && b->scale==.70f);
    }
    for (auto spell : {"Arc_Spell_ElinForgeIronSentinel","Arc_Spell_ElinIronThrall","Arc_Spell_ElinSummonClayGolem"}) {
        auto b=Find(spell);
        bool clay=std::string_view(spell).ends_with("ClayGolem");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)==(clay?"Arc_NPC_ElinClayGolem":"Arc_NPC_ElinIronGolem"));
        assert(std::string_view(b->npc)=="Arc_NPC_MagitechMechBiped" && b->scale==.70f);
    }
    for (auto spell : {"Arc_Spell_ElinAwakenTree","Arc_Spell_ElinSummonTreant"}) {
        auto b=Find(spell);
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinTreant");
        assert(std::string_view(b->npc)=="Arc_NPC_MycohydraStrider" && b->scale==.78f);
    }
    {
        auto b=Find("Arc_Spell_ElinAnimatedConstruct");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinAnimatedConstruct");
        assert(b->companionScale==1.f && std::string_view(b->npc)=="Arc_NPC_MagitechMechBiped" && b->scale==.70f);
        assert(!Find("Arc_Spell_ElinAnimatedConstructExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinSummonDeathKnight");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinDeathKnight");
        assert(b->companionScale==1.f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.92f);
        assert(!Find("Arc_Spell_ElinSummonDeathKnightExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinRaiseSkeleton");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinSkeletonWarrior");
        assert(b->companionScale==.85f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.68f);
        assert(!Find("Arc_Spell_ElinRaiseSkeletonExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinSummonSkeleton");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinSkeletonWarrior");
        assert(b->companionScale==.85f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.68f);
        assert(!Find("Arc_Spell_ElinSummonSkeletonExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinSkeletonWarrior");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinSkeletonWarrior");
        assert(b->companionScale==.92f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.68f);
        assert(!Find("Arc_Spell_ElinSkeletonWarriorExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinCrystalSkeleton");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinCrystalSkeleton");
        assert(b->companionScale==.90f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.68f);
        assert(!Find("Arc_Spell_ElinCrystalSkeletonExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinAnimateDead");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinGhoul");
        assert(b->companionScale==.85f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.68f);
        assert(!Find("Arc_Spell_ElinAnimateDeadExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinRaiseGhoul");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinGhoul");
        assert(b->companionScale==.90f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.68f);
        assert(!Find("Arc_Spell_ElinRaiseGhoulExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinSummonLesserDemon");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinLesserDemon");
        assert(b->companionScale==.78f && std::string_view(b->npc)=="Arc_NPC_MycohydraStrider" && b->scale==.62f);
        assert(!Find("Arc_Spell_ElinSummonLesserDemonExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinCallBoneGolem");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinBoneGolem");
        assert(b->companionScale==1.f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.92f);
        assert(!Find("Arc_Spell_ElinCallBoneGolemExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinBoneSpecterGolem");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinBoneSpecterGolem");
        assert(b->companionScale==.94f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.92f);
        assert(!Find("Arc_Spell_ElinBoneSpecterGolemExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinDreamGuardian");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinDreamGuardian");
        assert(b->companionScale==1.f && std::string_view(b->npc)=="Arc_NPC_MagitechMechShardwright" && b->scale==.63f);
        assert(!Find("Arc_Spell_ElinDreamGuardianExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinShadowWraith");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinShadowWraith");
        assert(b->companionScale==.9f && std::string_view(b->npc)=="Arc_NPC_HydromeycelMistCrawler" && b->scale==.62f);
        assert(!Find("Arc_Spell_ElinShadowWraithExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinBindWraith");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinShadowWraith");
        assert(b->companionScale==.85f && std::string_view(b->npc)=="Arc_NPC_HydromeycelMistCrawler" && b->scale==.62f);
        assert(!Find("Arc_Spell_ElinBindWraithExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinSummonWraith");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinShadowWraith");
        assert(b->companionScale==.95f && std::string_view(b->npc)=="Arc_NPC_HydromeycelMistCrawler" && b->scale==.62f);
        assert(!Find("Arc_Spell_ElinSummonWraithExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinStoneWraith");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinStoneWraith");
        assert(b->companionScale==.96f && std::string_view(b->npc)=="Arc_NPC_HydromeycelMistCrawler" && b->scale==.62f);
        assert(!Find("Arc_Spell_ElinStoneWraithExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinBloodThrall");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinBloodThrall");
        assert(b->companionScale==.92f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.74f);
        assert(!Find("Arc_Spell_ElinBloodThrallExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinSummonBloodServant");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinBloodThrall");
        assert(b->companionScale==.84f && std::string_view(b->npc)=="Arc_NPC_BoneGardenReclaimer" && b->scale==.74f);
        assert(!Find("Arc_Spell_ElinSummonBloodServantExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinSummonElemental");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinFireElemental");
        assert(b->companionScale==1.f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==1.f);
        assert(!Find("Arc_Spell_ElinSummonElementalExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinSpiritGuide");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinSpiritGuide");
        assert(b->companionScale==.82f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==1.f);
        assert(!Find("Arc_Spell_ElinSpiritGuideExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinSpiritCall");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinEchoSpirit");
        assert(b->companionScale==.93f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==1.f);
        assert(!Find("Arc_Spell_ElinSpiritCallExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinSummonFireWisp");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinFireWisp");
        assert(b->companionScale==.81f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_ElinSummonFireWispExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinSummonStormWisp");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinStormWisp");
        assert(b->companionScale==.84f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_ElinSummonStormWispExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinSummonShadowWisp");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinShadowWisp");
        assert(b->companionScale==.80f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_ElinSummonShadowWispExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinSummonPrismaticWisp");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinPrismaticWisp");
        assert(b->companionScale==.94f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_ElinSummonPrismaticWispExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinWispScout");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinScoutWisp");
        assert(b->companionScale==.68f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_ElinWispScoutExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinEliteWispScout");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinEliteScoutWisp");
        assert(b->companionScale==.85f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_ElinEliteWispScoutExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinScannerDrone");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinScannerDrone");
        assert(b->companionScale==.92f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_ElinScannerDroneExtra"));
    }
    {
        auto b=Find("Arc_Spell_ElinHolographicDecoy");
        assert(b && b->companionNPC && std::string_view(b->companionNPC)=="Arc_NPC_ElinHolographicDecoy");
        assert(b->companionScale==.83f && std::string_view(b->npc)=="Arc_NPC_FogWispSporeling" && b->scale==.74f);
        assert(!Find("Arc_Spell_ElinHolographicDecoyExtra"));
    }
    assert(!Find("Arc_Spell_ElinDeployTurret"));
    assert(!Find("Arc_Spell_ElinStoneGolemSuffix"));
    auto a=live.Open(),b=live.Open();
    assert(a!=b && live.Command(a,13,true)==0 && live.Command(b,14,true)==0);
    live.Target(a,41);
    assert(live.Command(a,13,false)==41 && live.Command(b,14,false)==0);
    live.Close(a);
    assert(live.Command(a,13,false)==-1 && live.Actor(b)==14);
    live.Clear();
}
