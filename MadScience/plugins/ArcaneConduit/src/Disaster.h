#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string_view>

namespace ARC::Disaster {
    enum class Kind { Flood, Deluge, Quake, Slide, Fire, Tremor, Rock, Thunder, Shards, Jagged, Slick, Dust, Rod, Sheet, Rain, Fog, Sun, Flare, Freeze, Cell, Dog, Heat, White, Breaking, Wise, Eye, Shadow, Heart, HSplash, HBolt, HGeyser, HStep, HJet, HPull, HBrine, HVortex, HPet, HFall, HBank, HSurge, HGiant, HGround, HPressure, HFluid, HEbb, HMastery, HVeil, HDeep, HCore, HPact, BSlice, BGust, BGrip, BLance, BTwist, BBurst, BSky, BStep, BVeil, BAir, BCalm, BGale, BStorm, BClaw, BJet, BInhale, BNova, BNeedles, BLift, BSlip, BHeart, BFlow, BInstinct, BReflex, BUnleash, BPressure, BBarrier, BCollapse, BMaster, Q0, Q1, Q2, Q3, Q4, Q5, Q6, Q7, Q8, Q9, Q10, Q11, Q12, Q13, Q14, Q15, Q16, Q17, Q18, Q19, Q20, Q21, CCharge, CBristle, CGore, CImpact, CHide, CBellow, CPin, CInstinct, CSpirit, CDoze, CEcho, CQuake, CThunder, CMaster, CDire, CHerd, CCalling, CBlast, VThorn, VGas, VWither, VLarva, VSwarm, VSerpent, VToad, VHulk, VBlood, VMaster, ABArrow, ABVolley, ABStatic, ABBurst, ABMag, ABRail, ABBeam, ABLance, ABAstral, ABVoid, ABDraw, ABCapacitor, ABBarrage, ABSlug, ABGlacial, ABLensed, ABMagnet, ABRend, ABVenom, ABCoil, ABPulse, ABMortar, ABBallista, ABCannon, ABBattery, ABTwin, ABTri, ABSnare, ABMine, ABFlare, ABSing, ABClock, ABInfArc, ABInfIce, ABInfStar, ABInfVoid, ASFrostline, ASRiftchain, ASCollapse, ASSwarm, ASSwap, ASMantle, ASCrystal, ASDischarge, ASCharge, ASCage, ASBarrier, ASOmega, ASRend, ASBurst, ASCyclone, ASGale, ASGust, ASPebble, ASEmber, ASShove, ASMini, ASBacklash, ASChill, ASSense, ACDart, ACGag, ACMelt, ACHemo, ACCryo, ACEtch, ACSpray, ACPool, ACReaction, ACTotal, ACNeutral, ACAura, ACWard, ACStep, ACCharge, CstAsh, CstFragments, CstIfrit, CstWave, CstHaze, CstBlast, CstWard, CstBreath, CstEye, CstIonic, CstSear, CstRain, CstPitch, CstVenom };
    struct Pattern {
        bool Cinderstorm() const { return kind>=Kind::CstAsh && kind<=Kind::CstVenom; }
        bool Converts() const { return kind==Kind::CstBlast || kind==Kind::CstEye ||
            kind==Kind::CstBreath || kind==Kind::CstVenom || kind==Kind::CstRain; }
        Kind kind;
        const char* key;
        const char* mesh;
        int cost;
        float reach, seconds;
        bool Acid() const { return kind>=Kind::ACDart && kind<=Kind::ACCharge; }
        bool AcidRay() const { return kind>=Kind::ACDart && kind<=Kind::ACSpray; }
        bool AcidSelf() const { return kind>=Kind::ACWard && kind<=Kind::ACCharge; }
        bool Astral() const { return kind>=Kind::ASFrostline && kind<=Kind::ASSense; }
        bool AstralRay() const { return (kind>=Kind::ASFrostline && kind<=Kind::ASCollapse) || (kind>=Kind::ASBurst && kind<=Kind::ASShove); }
        bool AstralAura() const { return kind==Kind::ASChill || kind==Kind::ASSense || kind==Kind::ASMantle || kind==Kind::ASBarrier || kind==Kind::ASCrystal || kind==Kind::ASOmega; }
        bool Ballistic() const { return kind>=Kind::ABArrow && kind<=Kind::ABInfVoid; }
        bool Arrow() const { return kind>=Kind::ABArrow && kind<=Kind::ABVenom; }
        bool Turret() const { return kind>=Kind::ABCoil && kind<=Kind::ABTri; }
        bool Trap() const { return kind>=Kind::ABSnare && kind<=Kind::ABSing; }
        bool Infusion() const { return kind>=Kind::ABClock && kind<=Kind::ABInfVoid; }
        bool Venom() const { return kind>=Kind::VThorn && kind<=Kind::VMaster; }
        bool Plant() const { return kind>=Kind::VThorn && kind<=Kind::VWither; }
        bool VenomSummon() const { return Venom() && !ToxicAura(); }
        bool ToxicAura() const { return kind==Kind::VBlood || kind==Kind::VMaster; }
        const char* VenomShot() const {
            switch (kind) {
                case Kind::VThorn: return "d2_fx_drd_thorn";
                case Kind::VWither: return "d2_fx_drd_witherseed";
                case Kind::VSerpent: return "d2_fx_drd_venomjav";
                case Kind::VToad: return "d2_fx_drd_venomglob";
                default: return nullptr;
            }
        }
        bool Cinder() const { return kind>=Kind::CCharge && kind<=Kind::CBlast; }
        bool Boar() const { return kind==Kind::CSpirit || kind==Kind::CDire || kind==Kind::CHerd; }
        bool Blessing() const {
            return kind==Kind::CBristle || kind==Kind::CImpact || kind==Kind::CHide ||
                kind==Kind::CInstinct || kind==Kind::CEcho || kind==Kind::CThunder ||
                kind==Kind::CMaster || kind==Kind::CCalling;
        }
        bool Rush() const { return kind==Kind::CCharge || kind==Kind::CPin || kind==Kind::CDoze; }
        // Only these skills apply their payload or order at a supplied point.
        constexpr bool ThornImpact() const {
            return kind==Kind::Q4 || (kind>=Kind::Q7 && kind<=Kind::Q12) || kind==Kind::Q17;
        }
        constexpr bool Thorn() const { return kind>=Kind::Q0 && kind<=Kind::Q21; }
        bool Wind() const { return kind>=Kind::BSlice && kind<=Kind::BMaster; }
        bool GaleKit() const { return kind>=Kind::BStep && kind<=Kind::BMaster; }
        bool AirPet() const { return kind==Kind::BAir || kind==Kind::BStorm; }
        bool WindAura() const {
            return AirPet() || kind==Kind::BVeil || kind==Kind::BCalm || kind==Kind::BGale ||
                kind==Kind::BSlip || kind==Kind::BHeart || (kind>=Kind::BFlow && kind<=Kind::BMaster);
        }
        bool Water() const { return kind>=Kind::HSplash && kind<=Kind::HPact; }
        bool Guardian() const { return kind==Kind::HPet || kind==Kind::HGiant; }
        bool WaterAura() const { return Water() && (kind>=Kind::HGround || kind==Kind::HBrine || Guardian()); }
        bool WaterPoint() const {
            return kind==Kind::HGeyser || kind==Kind::HStep || kind==Kind::HVortex ||
                kind==Kind::HFall || kind==Kind::HBank || kind==Kind::HSurge;
        }
        bool Tempest() const { return kind==Kind::Eye || kind==Kind::Wise || kind==Kind::Shadow || kind==Kind::Heart; }
        bool Aura() const { return kind==Kind::CstWard || kind==Kind::CstEye || AcidSelf() || kind==Kind::ACAura || AstralAura() || Infusion() || (Venom() && !Plant()) || Blessing() || Boar() || WindAura() || WaterAura() || Tempest() || kind==Kind::Heat || kind==Kind::Breaking; }
        bool StormPatch() const { return kind==Kind::White || kind==Kind::Rain || kind==Kind::Fog || kind==Kind::Sun; }
        bool Finisher() const { return kind==Kind::Sheet || kind==Kind::Flare || kind==Kind::Freeze; }
        bool Weather() const { return Cinderstorm() || (!Acid() && !Astral() && !Ballistic() && !Venom() && !Cinder() && !Water() && !Wind() && Aura()) || kind==Kind::Cell || kind==Kind::Dog || StormPatch() || Finisher() || kind==Kind::Dust || kind==Kind::Rod; }
        int Repeats() const { return Cinderstorm() ? 128 : WindAura() ? 128 : Wind() ? 6 : Water() ? 128 : kind==Kind::Breaking || kind==Kind::Heart ? 1000 : kind==Kind::Cell || kind==Kind::Dog || kind==Kind::Dust ? 2 : kind==Kind::Rod ? 3 : Finisher() ? 5 : 1; }
        bool Spokes() const { return kind==Kind::Shards || kind==Kind::Jagged || kind==Kind::Slick; }
        float Interval() const { return kind==Kind::Jagged ? .6f : kind==Kind::Shards ? 1.f : .36f; }
        bool Overhead() const { return kind==Kind::Rock || kind==Kind::Thunder; }
        bool Aimed() const { return kind==Kind::ASMini || kind==Kind::ASBacklash || (Cinderstorm() && !Aura()) || (Acid() && !AcidRay() && !Aura()) || kind==Kind::ASCage || kind==Kind::ASRend || kind==Kind::ASSwap || kind==Kind::ASCharge || kind==Kind::ASSwarm || Turret() || Trap() || Plant() || kind==Kind::CQuake || kind==Kind::BStep || kind==Kind::BLift || kind==Kind::BGrip || kind==Kind::BTwist || kind==Kind::BBurst || kind==Kind::BSky || WaterPoint() || kind==Kind::Dog || StormPatch() || Overhead() || kind==Kind::Rod || kind==Kind::Jagged || kind==Kind::Slick; }
        bool Ring() const { return kind==Kind::Deluge || kind==Kind::Quake; }
        bool Trail() const { return Spokes() || kind==Kind::Fire || kind==Kind::Tremor; }
    };
    inline constexpr Pattern patterns[]{
        {Kind::CstAsh,"CstAsh","d2_fx_cst_scorch",18,3.0f,5.0f},
        {Kind::CstFragments,"CstFragments","d2_fx_cm_meteor_stone",18,3.0f,5.0f},
        {Kind::CstIfrit,"CstIfrit","d2_fx_sel_firefly",18,9.0f,20.0f},
        {Kind::CstWave,"CstWave","d2_fx_wm_sundog",18,3.0f,6.0f},
        {Kind::CstHaze,"CstHaze","d2_fx_drd_venomglob",18,2.0f,5.0f},
        {Kind::CstBlast,"CstBlast","d2_fx_ctk_ember_chunk",18,1.6f,0.12f},
        {Kind::CstWard,"CstWard","d2_fx_cst_guard",18,1.0f,10.0f},
        {Kind::CstBreath,"CstBreath","d2_fx_ctk_ember_crescent",18,5.0f,0.12f},
        {Kind::CstEye,"CstEye","d2_fx_cst_guard",18,3.0f,20.0f},
        {Kind::CstIonic,"CstIonic","d2_fx_sel_stormorb",18,4.0f,6.0f},
        {Kind::CstSear,"CstSear","d2_fx_sel_firefly",18,1.6f,0.12f},
        {Kind::CstRain,"CstRain","d2_fx_cst_scorch",18,2.0f,5.0f},
        {Kind::CstPitch,"CstPitch","d2_fx_cst_pitch",18,2.0f,8.0f},
        {Kind::CstVenom,"CstVenom","d2_fx_drd_venomglob",18,1.6f,0.12f},
        {Kind::Flood,"FlashFlood","d2_fx_drd_floodwave",18,12.f,.88f},
        {Kind::Deluge,"Deluge","d2_fx_drd_wavecrest",24,10.f,1.68f},
        {Kind::Quake,"Earthquake","d2_fx_drd_quakeridge",24,9.f,1.2f},
        {Kind::Slide,"Landslide","d2_fx_drd_slideboulder",20,15.f,1.8f},
        {Kind::Fire,"Wildfire","d2_fx_drd_scorch",22,12.f,2.4f},
        {Kind::Tremor,"Tremor","d2_fx_drd_stonespike",16,9.f,1.2f},
        {Kind::Rock,"Rockfall","d2_fx_drd_boulder_fx",20,3.f,1.8f},
        {Kind::Thunder,"Thunderhead","d2_fx_brm_skybolt",26,6.f,5.2f},
        {Kind::Shards,"CrystalShards","d2_fx_em_shard",18,10.f,.56f},
        {Kind::Jagged,"JaggedEarth","d2_fx_em_spike",24,7.f,.48f},
        {Kind::Slick,"BlackIce","d2_fx_wm_iceslab",18,6.f,.72f},
        {Kind::Dust,"DiamondDust","d2_fx_wm_icicle",22,10.f,3.f},
        {Kind::Rod,"LightningRod","d2_fx_wm_lightningrod",26,18.f,6.f},
        {Kind::Sheet,"SheetLightning","d2_fx_wm_fulgurite",28,22.f,.96f},
        {Kind::Rain,"Rainfront","d2_fx_hyd_droplets",16,8.f,4.2f},
        {Kind::Fog,"FreezingFog","d2_fx_wm_frostspikes",18,8.f,4.2f},
        {Kind::Sun,"HighSun","d2_fx_wm_sundog",18,8.f,4.2f},
        {Kind::Flare,"SolarFlare","d2_fx_dm_eclipsesun",26,22.f,.96f},
        {Kind::Freeze,"WeatherFlashFreeze","d2_fx_wm_rimebloom",26,22.f,.96f},
        {Kind::Cell,"StormCell","d2_fx_sel_stormorb",20,9.f,3.f},
        {Kind::Dog,"SunDog","d2_fx_wm_sundog",20,14.f,4.f},
        {Kind::Heat,"Heatstroke","d2_fx_sel_firefly",18,5.f,8.f},
        {Kind::White,"Whiteout","d2_fx_wm_hailbed",32,12.f,4.2f},
        {Kind::Breaking,"BreakingWeather","d2_fx_sel_stormnode",30,24.f,30.f},
        {Kind::Wise,"Weatherwise","d2_fx_sel_stormshard",18,16.f,30.f},
        {Kind::Eye,"EyeOfTheTempest","d2_fx_brm_vortex_front",30,9.f,16.f},
        {Kind::Shadow,"RainShadow","d2_fx_hyd_crown",16,6.f,10.f},
        {Kind::Heart,"HeartOfTheTempest","d2_fx_rat_heart",22,20.f,30.f},
        {Kind::HSplash,"HydroWaterSplash","d2_fx_hyd_droplets",12,9.f,0.65f},
        {Kind::HBolt,"HydroWaterBolt","d2_fx_hyd_waterorb",14,18.f,0.85f},
        {Kind::HGeyser,"HydroGeyserBurst","d2_fx_hyd_geyser",18,5.f,1.00f},
        {Kind::HStep,"HydroSplashStep","d2_fx_hyd_drop_a",15,4.f,0.70f},
        {Kind::HJet,"HydroWaterJet","d2_fx_hyd_jetlance",17,20.f,0.68f},
        {Kind::HPull,"HydroUndertow","d2_fx_hyd_whirlpool",18,8.f,0.90f},
        {Kind::HBrine,"HydroBrineSkin","d2_fx_hyd_crown",20,5.f,12.00f},
        {Kind::HVortex,"HydroWhirlpoolBlast","d2_fx_hyd_whirlpool",22,7.f,3.00f},
        {Kind::HPet,"HydroSummonWaterElemental","d2_body_hyd_waterelemental",25,14.f,24.00f},
        {Kind::HFall,"HydroWaterfallBlast","d2_fx_hyd_waterfall",26,6.f,1.20f},
        {Kind::HBank,"HydroFogBank","d2_fx_hyd_puddle",19,8.f,6.00f},
        {Kind::HSurge,"HydroGreatDeluge","d2_fx_hyd_wavecrest",32,14.f,1.80f},
        {Kind::HGiant,"HydroSummonGreaterWaterElemental","d2_body_hyd_greaterelemental",35,18.f,24.00f},
        {Kind::HGround,"HydroSoakedGround","d2_fx_hyd_puddle",13,6.f,30.00f},
        {Kind::HPressure,"HydroHydraulicPressure","d2_fx_hyd_drop_b",14,10.f,30.00f},
        {Kind::HFluid,"HydroFluidBody","d2_fx_hyd_drop_c",15,5.f,20.00f},
        {Kind::HEbb,"HydroEbbandFlow","d2_fx_hyd_wavecrest",18,6.f,20.00f},
        {Kind::HMastery,"HydroHydromancyMastery","d2_fx_hyd_crown",20,10.f,30.00f},
        {Kind::HVeil,"HydroMistform","d2_fx_hyd_droplets",16,5.f,20.00f},
        {Kind::HDeep,"HydroDeepSaturation","d2_fx_hyd_waterorb",18,10.f,30.00f},
        {Kind::HCore,"HydroPressurizedCore","d2_fx_hyd_jetlance",18,10.f,30.00f},
        {Kind::HPact,"HydroTidePact","d2_fx_hyd_drop_a",20,4.f,30.00f},
        {Kind::BSlice,"BaroAirSlice","d2_fx_brm_swoosh",12,11.0f,0.52f},
        {Kind::BGust,"BaroGustPush","d2_fx_brm_jet",16,12.0f,1.15f},
        {Kind::BGrip,"BaroCycloneGrip","d2_fx_brm_vortex_back",20,7.0f,1.60f},
        {Kind::BLance,"BaroWindLance","d2_fx_brm_lance",23,24.0f,0.60f},
        {Kind::BTwist,"BaroMiniTornado","d2_fx_brm_vortex_front",24,8.0f,6.00f},
        {Kind::BBurst,"BaroTempest","d2_fx_brm_cell_front",32,9.0f,1.50f},
        {Kind::BSky,"BaroSkyCollapse","d2_fx_brm_skybolt",34,6.0f,0.90f},
        {Kind::BStep,"BaroZephyrStep","d2_fx_brm_swoosh",14,4.00f,0.65f},
        {Kind::BVeil,"BaroWindVeil","d2_fx_brm_cell_back",18,18.00f,8.00f},
        {Kind::BAir,"BaroSummonAirElemental","d2_body_brm_airelemental",28,16.00f,30.00f},
        {Kind::BCalm,"BaroCalmCell","d2_fx_brm_cell_base",23,6.00f,4.00f},
        {Kind::BGale,"BaroLivingGale","d2_body_brm_airelemental",34,5.00f,25.00f},
        {Kind::BStorm,"BaroSummonStormElemental","d2_body_brm_stormelemental",38,20.00f,50.00f},
        {Kind::BClaw,"BaroGaleClaw","d2_fx_brm_swoosh",13,4.00f,0.46f},
        {Kind::BJet,"BaroJetstream","d2_fx_brm_jet",21,15.00f,0.70f},
        {Kind::BInhale,"BaroInhale","d2_fx_brm_vortex_back",19,9.00f,0.66f},
        {Kind::BNova,"BaroShearNova","d2_fx_brm_cell_front",26,8.00f,0.84f},
        {Kind::BNeedles,"BaroNeedlingWinds","d2_fx_brm_needle",22,16.00f,0.80f},
        {Kind::BLift,"BaroUplift","d2_fx_brm_vortex_front",20,5.00f,0.85f},
        {Kind::BSlip,"BaroSlipstream","d2_fx_brm_jet",17,12.00f,6.00f},
        {Kind::BHeart,"BaroHeartoftheGale","d2_fx_brm_cell_base",32,8.00f,2.40f},
        {Kind::BFlow,"BaroAerodynamicFlow","d2_fx_brm_leaf_green",14,30.00f,30.00f},
        {Kind::BInstinct,"BaroGaleInstinct","d2_fx_brm_leaf_amber",14,14.00f,30.00f},
        {Kind::BReflex,"BaroStormbornReflexes","d2_fx_brm_skybolt",16,18.00f,30.00f},
        {Kind::BUnleash,"BaroUnleashMomentum","d2_fx_brm_cell_front",21,5.00f,30.00f},
        {Kind::BPressure,"BaroPressureMastery","d2_fx_brm_lance",18,30.00f,30.00f},
        {Kind::BBarrier,"BaroShearBarrier","d2_fx_brm_cell_back",16,18.00f,30.00f},
        {Kind::BCollapse,"BaroCollapseShear","d2_fx_brm_vortex_back",22,5.00f,30.00f},
        {Kind::BMaster,"BaroBaromancyMastery","d2_fx_brm_leaf_green",24,16.00f,30.00f},
        {Kind::Q0,"ThornThornbear","d2_fx_qr_bear_spike",12,6.f,1.f},
        {Kind::Q1,"ThornHarryingVolley","d2_fx_qr_bear_spike",3,6.f,1.f},
        {Kind::Q2,"ThornBristlingCharge","d2_fx_qr_bear_spike",8,6.f,1.f},
        {Kind::Q3,"ThornGoringRush","d2_fx_qr_bear_spike",12,6.f,1.f},
        {Kind::Q4,"ThornDrivingSpine","d2_body_qr_spine_wall",12,6.f,1.f},
        {Kind::Q5,"ThornBristleBurst","d2_fx_qr_bear_spike",10,6.f,1.f},
        {Kind::Q6,"ThornQuillStorm","d2_fx_qr_spikecoat_dart",7,6.f,1.f},
        {Kind::Q7,"ThornFesteringBarbs","d2_fx_qr_quill_shard",9,6.f,1.f},
        {Kind::Q8,"ThornBrambleSnare","d2_fx_qr_bramble",7,6.f,1.f},
        {Kind::Q9,"ThornCowingRoar","d2_fx_qr_bramble",8,6.f,1.f},
        {Kind::Q10,"ThornSporeburstPod","d2_body_qr_quill_nest",8,6.f,1.f},
        {Kind::Q11,"ThornQuillbloom","d2_body_qr_quill_nest",9,6.f,1.f},
        {Kind::Q12,"ThornQuillPack","d2_body_qr_quill_nest",12,6.f,1.f},
        {Kind::Q13,"ThornSpringtheAmbush","d2_fx_qr_bear_spike",10,6.f,1.f},
        {Kind::Q14,"ThornBarbedHide","d2_fx_qr_bear_spike",8,6.f,1.f},
        {Kind::Q15,"ThornAmbushTactics","d2_fx_qr_bramble",8,6.f,1.f},
        {Kind::Q16,"ThornAlphaofthePack","d2_fx_qr_spikecoat_dart",8,6.f,1.f},
        {Kind::Q17,"ThornLieinWait","d2_fx_qr_spikecoat_dart",8,6.f,1.f},
        {Kind::Q18,"ThornFlankthePrey","d2_fx_qr_spikecoat_dart",8,6.f,1.f},
        {Kind::Q19,"ThornHoldThemOff","d2_fx_qr_spikecoat_dart",8,6.f,1.f},
        {Kind::Q20,"ThornSplitQuills","d2_fx_qr_quill_shard",8,6.f,1.f},
        {Kind::Q21,"ThornStampede","d2_fx_qr_bear_spike",8,6.f,1.f},
        {Kind::CCharge,"CinderBoarCharge","d2_fx_ctk_hoof_crater",11,10.f,0.55f},
        {Kind::CBristle,"CinderBristle","d2_fx_ctk_tusk_shard",15,7.f,14.f},
        {Kind::CGore,"CinderTuskGore","d2_fx_ctk_tusk_shard",9,3.f,0.4f},
        {Kind::CImpact,"CinderImpact","d2_fx_ctk_hoof_crater",12,6.f,25.f},
        {Kind::CHide,"CinderThickHide","d2_fx_ctk_ember_chunk",14,8.f,25.f},
        {Kind::CBellow,"CinderEmberBellow","d2_fx_ctk_ember_crescent",19,7.f,0.8f},
        {Kind::CPin,"CinderPinningCharge","d2_fx_ctk_tusk_shard",20,12.f,0.65f},
        {Kind::CInstinct,"CinderHerdInstinct","d2_fx_ctk_ember_chunk",14,8.f,25.f},
        {Kind::CSpirit,"CinderSpiritBoar","d2_body_ctk_spirit_boar",20,12.f,24.f},
        {Kind::CDoze,"CinderBulldoze","d2_fx_ctk_hoof_crater",22,15.f,0.85f},
        {Kind::CEcho,"CinderPrimalEcho","d2_body_ctk_ember_runt",18,10.f,25.f},
        {Kind::CQuake,"CinderCinderQuake","d2_fx_ctk_quake_rim",26,8.f,1.1f},
        {Kind::CThunder,"CinderRollingThunder","d2_fx_ctk_quake_rim",17,8.f,25.f},
        {Kind::CMaster,"CinderBoarMastery","d2_fx_ctk_ember_crescent",20,8.f,25.f},
        {Kind::CDire,"CinderDireBoar","d2_body_ctk_dire_boar",28,14.f,28.f},
        {Kind::CHerd,"CinderCalloftheHerd","d2_body_ctk_cinder_sow",42,14.f,25.f},
        {Kind::CCalling,"CinderHerdCalling","d2_body_ctk_ember_runt",21,10.f,25.f},
        {Kind::CBlast,"CinderDetonateHerd","d2_fx_ctk_ember_chunk",30,8.f,3.f},
        {Kind::VThorn,"VenomThornBloom","d2_body_drd_thornbloom",12,16.f,60.f},
        {Kind::VGas,"VenomGasSpore","d2_body_drd_gasspore",16,5.f,60.f},
        {Kind::VWither,"VenomWitherbloom","d2_body_drd_witherbloom",22,20.f,60.f},
        {Kind::VLarva,"VenomLarvaBrood","d2_body_drd_larva",10,11.f,28.f},
        {Kind::VSwarm,"VenomItchSwarm","d2_body_drd_swarm",15,12.f,30.f},
        {Kind::VSerpent,"VenomSerpentGuard","d2_body_drd_serpent",20,17.f,32.f},
        {Kind::VToad,"VenomBogToads","d2_body_drd_toad",22,15.f,32.f},
        {Kind::VHulk,"VenomVenomHulk","d2_body_drd_hulk",38,14.f,40.f},
        {Kind::VBlood,"VenomToxicBlood","d2_fx_drd_venomglob",14,9.f,35.f},
        {Kind::VMaster,"VenomBlightMastery","d2_fx_drd_witherseed",25,18.f,35.f},
        {Kind::ABArrow,"BallisticArrow","d2_fx_ab_arrow",9,28.f,0.55f},
        {Kind::ABVolley,"BallisticVolley","d2_fx_ab_arrow",10,26.f,0.55f},
        {Kind::ABStatic,"BallisticStatic","d2_fx_ab_arrow",11,32.f,0.55f},
        {Kind::ABBurst,"BallisticBurst","d2_fx_ab_arrow",12,30.f,3.6f},
        {Kind::ABMag,"BallisticMag","d2_fx_ab_shell",13,30.f,0.6f},
        {Kind::ABRail,"BallisticRail","d2_fx_ab_arrow",14,45.f,0.4f},
        {Kind::ABBeam,"BallisticBeam","d2_fx_ab_arrow",15,38.f,0.4f},
        {Kind::ABLance,"BallisticLance","d2_fx_ab_arrow",16,38.f,0.45f},
        {Kind::ABAstral,"BallisticAstral","d2_fx_ab_arrow",17,35.f,0.55f},
        {Kind::ABVoid,"BallisticVoid","d2_fx_ab_arrow",18,42.f,0.45f},
        {Kind::ABDraw,"BallisticDraw","d2_fx_ab_arrow",19,30.f,0.55f},
        {Kind::ABCapacitor,"BallisticCapacitor","d2_fx_ab_capacitor",16,33.f,0.55f},
        {Kind::ABBarrage,"BallisticBarrage","d2_fx_ab_capacitor",17,33.f,0.55f},
        {Kind::ABSlug,"BallisticSlug","d2_fx_ab_shell",18,33.f,0.55f},
        {Kind::ABGlacial,"BallisticGlacial","d2_fx_ab_prism",19,33.f,0.55f},
        {Kind::ABLensed,"BallisticLensed","d2_fx_ab_prism",20,39.f,0.55f},
        {Kind::ABMagnet,"BallisticMagnet","d2_fx_ab_arrow",21,33.f,0.55f},
        {Kind::ABRend,"BallisticRend","d2_fx_ab_prism",22,33.f,0.55f},
        {Kind::ABVenom,"BallisticVenom","d2_fx_ab_arrow",23,33.f,0.55f},
        {Kind::ABCoil,"BallisticCoil","d2_body_ab_coil",19,16.f,16.f},
        {Kind::ABPulse,"BallisticPulse","d2_body_ab_pulsecoil",20,6.f,16.f},
        {Kind::ABMortar,"BallisticMortar","d2_body_ab_mortar",21,22.f,18.f},
        {Kind::ABBallista,"BallisticBallista","d2_body_ab_ballista",22,28.f,18.f},
        {Kind::ABCannon,"BallisticCannon","d2_body_ab_cannon",23,24.f,20.f},
        {Kind::ABBattery,"BallisticBattery","d2_body_ab_battery",24,7.f,18.f},
        {Kind::ABTwin,"BallisticTwin","d2_body_ab_coil",25,15.f,14.f},
        {Kind::ABTri,"BallisticTri","d2_body_ab_coil",26,14.f,14.f},
        {Kind::ABSnare,"BallisticSnare","d2_body_ab_snare",27,4.f,25.f},
        {Kind::ABMine,"BallisticMine","d2_body_ab_mine",28,5.f,30.f},
        {Kind::ABFlare,"BallisticFlare","d2_body_ab_flare",29,6.f,30.f},
        {Kind::ABSing,"BallisticSing","d2_body_ab_singularity",19,7.f,30.f},
        {Kind::ABClock,"BallisticClock","d2_fx_ab_coil",20,24.f,12.f},
        {Kind::ABInfArc,"BallisticInfArc","d2_fx_ab_arrow",21,24.f,20.f},
        {Kind::ABInfIce,"BallisticInfIce","d2_fx_ab_arrow",22,24.f,20.f},
        {Kind::ABInfStar,"BallisticInfStar","d2_fx_ab_arrow",23,24.f,20.f},
        {Kind::ABInfVoid,"BallisticInfVoid","d2_fx_ab_arrow",24,24.f,20.f},
        {Kind::ASFrostline,"AstralFrostline","d2_fx_asm_lance",10,26.f,0.55f},
        {Kind::ASRiftchain,"AstralRiftchain","d2_fx_asm_shard_s",12,23.f,0.65f},
        {Kind::ASCollapse,"AstralCollapse","d2_fx_asm_shard",14,18.f,0.8f},
        {Kind::ASSwarm,"AstralSwarm","d2_body_asm_wisp",16,12.f,30.0f},
        {Kind::ASSwap,"AstralSwap","d2_fx_asm_chip_a",18,4.f,0.6f},
        {Kind::ASMantle,"AstralMantle","d2_fx_asm_mantleplate",20,4.f,12.0f},
        {Kind::ASCrystal,"AstralCrystal","d2_body_asm_crystal",22,6.f,32.0f},
        {Kind::ASDischarge,"AstralDischarge","d2_fx_asm_chip_b",24,8.f,0.75f},
        {Kind::ASCharge,"AstralCharge","d2_fx_asm_lance",26,18.f,3.6f},
        {Kind::ASCage,"AstralCage","d2_fx_asm_cagebar",28,3.f,8.0f},
        {Kind::ASBarrier,"AstralBarrier","d2_fx_asm_shard_s",30,6.f,10.0f},
        {Kind::ASOmega,"AstralOmega","d2_body_asm_omega",32,16.f,40.0f},
        {Kind::ASRend,"AstralRend","d2_fx_asm_soulgem",34,10.f,1.5f},
        {Kind::ASBurst,"AstralBurst","d2_fx_asm_shard_s",9,19.0f,0.5f},
        {Kind::ASCyclone,"AstralCyclone","d2_fx_asm_corona",10,16.0f,0.5f},
        {Kind::ASGale,"AstralGale","d2_fx_asm_lance",11,26.0f,0.5f},
        {Kind::ASGust,"AstralGust","d2_fx_asm_shard",12,16.0f,0.4f},
        {Kind::ASPebble,"AstralPebble","d2_fx_asm_chip_a",13,18.0f,0.5f},
        {Kind::ASEmber,"AstralEmber","d2_fx_asm_chip_b",14,18.0f,0.5f},
        {Kind::ASShove,"AstralShove","d2_fx_asm_shard_s",15,15.0f,0.4f},
        {Kind::ASMini,"AstralMini","d2_fx_asm_corona",16,3.0f,0.6f},
        {Kind::ASBacklash,"AstralBacklash","d2_fx_asm_soulgem",17,4.0f,0.6f},
        {Kind::ASChill,"AstralChill","d2_fx_asm_halo",18,5.0f,10.0f},
        {Kind::ASSense,"AstralSense","d2_fx_asm_halo",19,22.0f,0.6f},
        {Kind::ACDart,"AcidDart","d2_fx_acd_dart",10,24.f,0.55f},
        {Kind::ACGag,"AcidGag","d2_fx_acd_gob",16,20.f,0.6f},
        {Kind::ACMelt,"AcidMelt","d2_fx_acd_meltglob",16,22.f,0.65f},
        {Kind::ACHemo,"AcidHemo","d2_fx_acd_hemoglob",21,22.f,0.65f},
        {Kind::ACCryo,"AcidCryo","d2_fx_acd_glass_a",18,20.f,0.6f},
        {Kind::ACEtch,"AcidEtch","d2_fx_acd_etch",16,26.f,0.55f},
        {Kind::ACSpray,"AcidSpray","d2_fx_acd_spraydrop",22,13.f,0.55f},
        {Kind::ACPool,"AcidPool","d2_fx_acd_sludge",19,4.f,4.0f},
        {Kind::ACReaction,"AcidReaction","d2_fx_acd_flask",22,5.f,0.65f},
        {Kind::ACTotal,"AcidTotal","d2_fx_acd_crown",32,3.f,0.75f},
        {Kind::ACNeutral,"AcidNeutral","d2_fx_acd_salt_a",12,4.f,0.35f},
        {Kind::ACAura,"AcidAura","d2_fx_acd_bubbles",26,4.f,8.0f},
        {Kind::ACWard,"AcidWard","d2_fx_acd_salt_b",12,2.f,8.0f},
        {Kind::ACStep,"AcidStep","d2_fx_acd_glass_b",14,4.f,2.0f},
        {Kind::ACCharge,"AcidCharge","d2_fx_acd_glass_c",8,1.f,0.5f},
    };
    // Derived on each admission. Expiration never cancels a running spell.
    struct FieldSlots {
        std::size_t used{};
        bool weather{};
        void Include(const Pattern& pattern) {
            weather=true;
            if (!pattern.Aura()) ++used;
        }
        std::size_t Limit(std::size_t configured) const {
            return weather ? std::max<std::size_t>(configured,6) : configured;
        }
        bool Full(std::size_t configured) const { return used>=Limit(configured); }
    };
    inline const Pattern* Find(std::string_view key) {
        for (const auto& p:patterns) if (key==p.key) return &p;
        return nullptr;
    }

    inline Kind EyePhase(int pulse) {
        constexpr Kind phases[]{Kind::Rain,Kind::Sun,Kind::Fog};
        return phases[(pulse-1)%3];
    }
    inline double Power(bool hot,bool wise) {
        return (hot ? 1.23 : 1.)*(wise ? 1.20 : 1.);
    }
    struct Shelter {
        float previous{}, remaining{25.f};
        float Refund(float health) {
            const float caught=std::min(remaining,.23f*std::max(0.f,previous-health));
            remaining-=caught;
            previous=health;
            return caught;
        }
    };

    // A discharge spends the weather charge, without drying the physical coat.
    struct Hydraulic {
        int saturation{}, cuts{};
        float wet{}, wound{}, cracked{}, bleedClock{};
        static float Physical(float damage,float armor,bool open) {
            return damage*100.f/(100.f+std::max(0.f,armor)*(open ? .25f : .5f));
        }
        static int Wounds(float dealt,float rate) {
            return std::clamp(int(std::floor(dealt*rate)),0,30);
        }
        int Bleed(float dt) {
            if (!cuts) return 0;
            bleedClock+=std::min(std::max(0.f,dt),std::max(wound,0.f));
            const int ticks=int(bleedClock+.00001f);
            bleedClock-=ticks;
            return ticks*cuts;
        }
        bool Soak(int n) {
            wet=6.f;
            saturation+=n;
            if (saturation<12) return false;
            saturation-=12;
            return true;
        }
        // Waterfall can only harvest wounds that were open before this hit.
        int Wound(int n,bool waterfall) {
            if (!waterfall) return Cut(n,false);
            const int hits=Cut(0,true);
            if (n>0) Cut(std::min(n,29),false);
            return hits;
        }
        int Cut(int n,bool harvest) {
            if (n) { if (!cuts) bleedClock=0; cuts+=n; wound=8.f; }
            if (!cuts || (!harvest && cuts<30)) return 0;
            const int hits=std::clamp(cuts/2,1,6);
            cuts=0;
            return hits;
        }
        bool Age(float dt) {
            if ((wet-=dt)<=0) saturation=0;
            if ((wound-=dt)<=0) cuts=0;
            cracked-=dt;
            return saturation || cuts || cracked>0;
        }
    };
    struct WindMarks {
        int shear{}, momentum{};
        float shearTime{}, momentumTime{}, slam{};
        void Add(int s,int m) {
            if (s) { shear=std::min(5,shear+s); shearTime=4.f; }
            if (m) { momentum=std::min(6,momentum+m); momentumTime=8.f; }
        }
        int Spend(Kind k) {
            int hits=0;
            if (k==Kind::BSky) { hits=shear; shear=0; }
            if (k==Kind::BLance && momentum) { hits=std::max(1,momentum/2); momentum=0; }
            return hits;
        }
        bool Age(float dt) {
            if ((shearTime-=dt)<=0) shear=0;
            if ((momentumTime-=dt)<=0) momentum=0;
            slam-=dt;
            return shear || momentum || slam>0;
        }
    };
    struct WeatherMark {
        WindMarks wind;
        Hydraulic hydraulic;
        int soaked{}, rimed{}, parched{};
        int lungs{}, miasma{}, exhaustion{};
        float breathTime{}, toxinTime{}, toxinClock{}, heatTime{};
        int ConsumeToxin() {
            int damage=miasma*int(toxinTime+toxinClock+.0001f);
            miasma=0; toxinTime=toxinClock=0;
            return damage;
        }
        int PoisonTick(float dt) {
            if (!miasma || dt<=0) return 0;
            toxinClock+=std::min(toxinTime,dt);
            int ticks=int(toxinClock+.0001f);
            toxinClock-=ticks;
            int damage=miasma*ticks;
            if ((toxinTime-=dt)<=0) ConsumeToxin();
            return damage;
        }
        int embers{};
        float burning{}, burnClock{};
        void Kindle(int stacks,float seconds) {
            if (stacks<=0) return;
            embers=std::min(20,embers+stacks);
            burning=std::max(burning,seconds);
            AddHeat(stacks);
        }
        int ConsumeBurn() {
            const int left=embers*int(burning+burnClock+.0001f);
            embers=0; burning=burnClock=0;
            return left;
        }
        int Burn(float dt) {
            if (!embers || dt<=0) return 0;
            burnClock+=std::min(burning,dt);
            const int ticks=int(burnClock+.0001f);
            burnClock-=ticks;
            const int amount=embers*ticks;
            if ((burning-=dt)<=0) ConsumeBurn();
            return amount;
        }
        float hotTime{};
        void AddRime(int n) { rimed=std::min(10,rimed+n); rimeTime=5.f; }
        void AddHeat(int n) { parched=std::min(10,parched+n); hotTime=5.f; }
        bool Break(Kind k) {
            if ((k==Kind::Sheet && soaked==10) || (k==Kind::Freeze && rimed==10) ||
                (k==Kind::Flare && parched==10)) return Harvest(k,0.f)>0;
            return false;
        }
        int Harvest(Kind k,float wet) {
            if (k==Kind::Sheet) return Spend(wet);
            if (k!=Kind::Flare && k!=Kind::Freeze) return 0;
            auto& stacks=k==Kind::Flare ? parched : rimed;
            auto& time=k==Kind::Flare ? hotTime : rimeTime;
            const int hits=stacks ? std::clamp(stacks/2,1,5) : 0;
            stacks=0;
            time=0.f;
            return hits;
        }
        float wetTime{}, rimeTime{}, spentTime{};
        void AddWater(int n) { soaked=std::min(10,soaked+n); wetTime=5.f; }
        int Saturation() const { return std::max(soaked,hydraulic.saturation); }
        int Riptide(int incoming) {
            const int stacks=std::min(12,Saturation()+incoming);
            if (stacks) {
                hydraulic.saturation=0;
                hydraulic.wet=wetTime=0;
                soaked=0;
                spentTime=5.f;
            }
            return stacks;
        }
        // A cold front catches extra spray. A warm front turns spray into mist.
        void WindSpray(int stacks) {
            if (!stacks || !soaked) return;
            if (rimed) AddRime(1);
            if (parched) --parched;
            wetTime=std::max(wetTime,2.f);
        }
        int Charge(float wet) const {
            const int ambient=spentTime>0 || !(wet>=.2f) ? 0 : int(std::min(1.f,wet)*10.f);
            return std::max(soaked,ambient);
        }
        int Spend(float wet) {
            const int n=Charge(wet);
            if (!n) return 0;
            soaked=0; wetTime=0; spentTime=5.f;
            return std::clamp(n/2,1,5);
        }
        bool Age(float dt) {
            if ((wetTime-=dt)<=0) soaked=0;
            if ((rimeTime-=dt)<=0) rimed=0;
            if ((hotTime-=dt)<=0) parched=0;
            if ((breathTime-=dt)<=0) lungs=0;
            if ((heatTime-=dt)<=0) exhaustion=0;
            spentTime-=dt;
            const bool gust=wind.Age(dt);
            return hydraulic.Age(dt) || miasma || lungs || exhaustion || embers || gust || soaked || parched || rimeTime>0 || spentTime>0;
        }
    };

    // Distances are metres. Radius scales reach and fan density. Lifetime
    // scales travel time and the time a patch remains after the front passes.
    struct Plan {
        const Pattern* pattern{};
        float reach{}, travel{}, linger{}, elapsed{};
        int lanes{}, steps{}, tail{}, done{};
        float cadence{};
        float Life() const { return travel+linger; }
        int Total() const { return steps+tail; }
        float Fraction(int step) const { return std::clamp(float(step)/steps,0.f,1.f); }
        int Hits() const {
            if (pattern->Cinderstorm()) return steps;
            if (pattern->Acid()) return pattern->kind==Kind::ACPool || pattern->kind==Kind::ACAura ? steps : 1;
            if (pattern->Wind()) {
                switch (pattern->kind) {
                    case Kind::BAir: case Kind::BStorm: case Kind::BGale: case Kind::BHeart:
                    case Kind::BTwist: case Kind::BGrip: return steps;
                    case Kind::BBurst: return 2;
                    case Kind::BGust: return 4;
                    default: return 1;
                }
            }
            if (pattern->Water()) {
                const auto k=pattern->kind;
                return k==Kind::HVortex || k==Kind::HBank || k==Kind::HEbb ||
                    k==Kind::HMastery || k==Kind::HVeil || pattern->Guardian() ? steps : 1;
            }
            if (pattern->Tempest() && pattern->kind!=Kind::Heart) return steps;
            if (pattern->StormPatch()) return (steps+1)/2;
            if (pattern->kind==Kind::Cell || pattern->kind==Kind::Dog || pattern->kind==Kind::Heat) return steps;
            if (pattern->kind==Kind::Thunder || pattern->kind==Kind::Rod || pattern->kind==Kind::Dust) return steps;
            return tail ? 1+int((linger+.0001f)/pattern->Interval()) : 1;
        }
        void Set(const Pattern& p,float size,float duration,bool hot=false) {
            pattern=&p;
            reach=p.reach*size;
            travel=p.seconds*duration;
            linger=p.Trail() ? (p.kind==Kind::Fire ? 2.52f : p.kind==Kind::Jagged ? 4.2f : 2.f)*duration : 0.f;
            lanes=(p.Ring() || p.Spokes()) ? 8 : p.kind==Kind::Flood ? std::clamp(int(std::round(6*size)),4,9) :
                p.kind==Kind::Slide || p.kind==Kind::Fire ? std::clamp(int(std::round(3*size)),2,5) : 1;
            steps=p.kind==Kind::Thunder ? 1+int((travel-.04f)/.32f) :
                p.kind==Kind::Rock ? 1 : std::max(12,int(std::ceil(reach/.8f)));
            // Keep pulse boundaries exact even after a missed frame.
            tail=p.Spokes() ? int(std::ceil(linger/.1f-.0001f)) : linger>0 ? int(std::round(linger/.12f)) : 0;
            cadence=0.f;
            if (p.Cinderstorm()) {
                lanes=p.kind==Kind::CstPitch ? 8 : p.kind==Kind::CstAsh ? 4 : p.kind==Kind::CstRain ? 3 :
                    p.kind==Kind::CstIfrit ? 2 : p.kind==Kind::CstHaze ? 5 : 1;
                cadence=p.seconds<1.f ? travel : p.kind==Kind::CstIfrit ? 2.f : 1.f;
            } else if (p.Acid()) {
                lanes=p.kind==Kind::ACSpray ? 5 : p.kind==Kind::ACPool ? 6 : p.Aura() ? 3 : 1;
                cadence=p.AcidRay() ? .025f : p.kind==Kind::ACPool ? .5f : p.kind==Kind::ACAura ? 1.f : .05f;
            } else if (p.Astral()) {
                lanes=p.kind==Kind::ASCollapse ? 5 : p.kind==Kind::ASCage || p.kind==Kind::ASSwap ||
                    p.kind==Kind::ASDischarge ? 8 : p.kind==Kind::ASMantle || p.kind==Kind::ASBarrier ? 4 : 1;
                cadence=p.AstralRay() ? .025f : .1f;
            } else if (p.Ballistic()) {
                lanes=p.kind==Kind::ABVolley ? 5 : p.kind==Kind::ABTwin ? 2 :
                    p.kind==Kind::ABTri || p.kind==Kind::ABAstral ? 3 : 1;
                cadence=p.Arrow() ? .025f : .1f;
            } else if (p.Venom()) {
                cadence=.1f;
            } else if (p.Cinder()) {
                if (p.Boar() || p.Blessing()) {
                    lanes=p.kind==Kind::CHerd ? 6 : 1;
                    cadence=.20f;
                } else if (p.kind==Kind::CBlast) steps=15;
                else steps=std::clamp(int(std::ceil(reach/.5f)),10,96);
            } else if (p.Wind()) {
                lanes=p.kind==Kind::BTwist ? 8 : 1;
                if (p.WindAura()) cadence=p.AirPet() ? 1.f : p.kind==Kind::BHeart ? .4f : p.kind==Kind::BGale ? 2.f : .5f;
                else if (p.kind==Kind::BTwist || p.kind==Kind::BGrip) cadence=p.kind==Kind::BTwist ? .5f : .4f;
                else steps=p.kind==Kind::BBurst || p.kind==Kind::BSky ? 12 : std::max(12,int(std::ceil(reach/.5f)));
            } else if (p.Water()) {
                const auto k=p.kind;
                lanes=k==Kind::HSplash ? 5 : k==Kind::HSurge ? 8 : 1;
                if (p.WaterAura()) cadence=p.Guardian() ? .8f : k==Kind::HBrine || k==Kind::HFluid ? .25f : 1.f;
                else if (k==Kind::HVortex || k==Kind::HBank) cadence=.5f;
                else steps=k==Kind::HSurge || k==Kind::HSplash || k==Kind::HBolt || k==Kind::HJet ?
                    std::max(12,int(std::ceil(reach/.55f))) : 8;
            } else if (p.Tempest()) {
                cadence=p.kind==Kind::Eye ? .4f : p.kind==Kind::Wise ? 2.f : p.kind==Kind::Shadow ? .5f : .2f;
            } else if (p.kind==Kind::Cell || p.kind==Kind::Dog || p.Aura()) {
                cadence=p.kind==Kind::Cell ? .24f : p.kind==Kind::Dog ? .32f : p.kind==Kind::Heat ? .5f : .2f;
            } else if (p.StormPatch()) {
                lanes=p.kind==Kind::Rain || p.kind==Kind::White ? 8 : p.kind==Kind::Fog ? 5 : 1;
                cadence=.16f;
            } else if (p.Weather()) {
                lanes=p.kind==Kind::Dust ? std::clamp(int(std::round(size*5)),3,7) : 1;
                if (p.Finisher()) steps=5;
                else cadence=p.kind==Kind::Rod ? .48f : .32f;
            }
            if (cadence>0) {
                if (hot && !p.Aura()) cadence/=1.22f;
                steps=std::max(1,int(travel/cadence+.0001f));
            }
            elapsed=0;
            done=0;
        }
        float Due(int n) const {
            if (cadence>0) return std::min(travel,cadence*n);
            if (pattern->Finisher()) return travel*(n-.75f)/5.f;
            if (pattern->kind==Kind::Thunder) return .04f+(n-1)*.32f;
            if (pattern->Spokes() && n>steps) return travel+std::min(linger,(n-steps)*.1f);
            return n<=steps ? travel*n/steps : travel+linger*(n-steps)/tail;
        }
        template<class F> bool Advance(float dt,F tick) {
            if (dt>0 && std::isfinite(dt)) elapsed=std::min(Life(),elapsed+dt);
            while (done<Total() && Due(done+1)<=elapsed+.00001f) tick(++done);
            return elapsed<Life();
        }
    };
}
