Scriptname arc_alchemybridge Hidden
{Runtime lookup for Lost Art of Alchemy without mastering it.

 The Creation is Lost Art of Alchemy (SenterPat). Its plugin file is
 poisons.esm — that is the name Game.IsPluginInstalled / GetFormFromFile
 need. It is a Small Master (FE), so this plugin must not list it as MAST
 and must not bake its FormIDs. Pass the in-file object ID (last six hex
 digits, no FE prefix).

 Starfield types: ALCH = Potion, IRES = Resource, HAZD = Hazard.
 There is no Ingredient script type.

    If arc_alchemybridge.IsLoaded()
        Potion venom = arc_alchemybridge.GetPotion("PSN_01_Venom_Proxy")
        Resource toxin = arc_alchemybridge.GetNaturalToxin()
        Game.GetPlayer().AddItem(venom, 1)
        Game.GetPlayer().AddItem(toxin, 1)
    EndIf
}

String Function PluginFile() Global
    Return "poisons.esm"
EndFunction

Bool Function IsLoaded() Global
    Return Game.IsPluginInstalled("poisons.esm")
EndFunction

Form Function Lookup(Int aiLocalID) Global
    If aiLocalID == 0 || !IsLoaded()
        Return None
    EndIf
    ; Compact object ID first (ESL/Small convention). If the engine wants the
    ; in-file master index (Starfield = 00, local = 01), try 0x01xxxxxx next.
    Form found = Game.GetFormFromFile(aiLocalID, "poisons.esm")
    If found
        Return found
    EndIf
    Return Game.GetFormFromFile(aiLocalID + 0x01000000, "poisons.esm")
EndFunction

Potion Function GetPotion(String asEditorID) Global
    Return Lookup(PotionID(asEditorID)) as Potion
EndFunction

Resource Function GetResource(String asEditorID) Global
    Return Lookup(ResourceID(asEditorID)) as Resource
EndFunction

Hazard Function GetHazard(String asEditorID) Global
    Return Lookup(HazardID(asEditorID)) as Hazard
EndFunction

Form Function GetAlchemyForm(String asEditorID) Global
    Form found = GetPotion(asEditorID) as Form
    If found
        Return found
    EndIf
    found = GetResource(asEditorID) as Form
    If found
        Return found
    EndIf
    Return GetHazard(asEditorID) as Form
EndFunction

Int Function PlayerCount(String asEditorID) Global
    Form item = GetAlchemyForm(asEditorID)
    If !item
        Return 0
    EndIf
    Return Game.GetPlayer().GetItemCount(item)
EndFunction

Function GiveToPlayer(String asEditorID, Int aiCount = 1) Global
    Form item = GetAlchemyForm(asEditorID)
    If !item || aiCount <= 0
        Return
    EndIf
    Game.GetPlayer().AddItem(item, aiCount, True)
EndFunction

Int Function PotionCount() Global
    Return 118
EndFunction

Int Function ResourceCount() Global
    Return 33
EndFunction

Int Function HazardCount() Global
    Return 43
EndFunction

; Generated lookups (118 potions, 33 resources, 43 hazards).
; Re-run gen_alchemy_bridge.py after a Lost Art of Alchemy update.

; Named Lost Art of Alchemy Natural IRES. These are Resource, not MiscObject.

Resource Function GetNaturalFiber() Global
    Return GetResource("ResOrgCommonFiber_Natural")
EndFunction

Resource Function GetNaturalMetabolicAgent() Global
    Return GetResource("ResOrgCommonMetabolicAgent_Natural")
EndFunction

Resource Function GetNaturalNutrient() Global
    Return GetResource("ResOrgCommonNutrient_Natural")
EndFunction

Resource Function GetNaturalSealant() Global
    Return GetResource("ResOrgCommonSealant_Natural")
EndFunction

Resource Function GetNaturalStructural() Global
    Return GetResource("ResOrgCommonStructural_Natural")
EndFunction

Resource Function GetNaturalToxin() Global
    Return GetResource("ResOrgCommonToxin_Natural")
EndFunction

Resource Function GetNaturalBiosuppressant() Global
    Return GetResource("ResOrgExoticBiosuppressant_Natural")
EndFunction

Resource Function GetNaturalHypercatalyst() Global
    Return GetResource("ResOrgExoticHypercatalyst_Natural")
EndFunction

Resource Function GetNaturalLubricant() Global
    Return GetResource("ResOrgExoticLubricant_Natural")
EndFunction

Resource Function GetNaturalPolymer() Global
    Return GetResource("ResOrgExoticPolymer_Natural")
EndFunction

Resource Function GetNaturalSolvent() Global
    Return GetResource("ResOrgExoticSolvent_Natural")
EndFunction

Resource Function GetNaturalStimulant() Global
    Return GetResource("ResOrgExoticStimulant_Natural")
EndFunction

Resource Function GetNaturalAdhesive() Global
    Return GetResource("ResOrgRareAdhesive_Natural")
EndFunction

Resource Function GetNaturalAminoAcids() Global
    Return GetResource("ResOrgRareAminoAcids_Natural")
EndFunction

Resource Function GetNaturalAnalgesic() Global
    Return GetResource("ResOrgRareAnalgesic_Natural")
EndFunction

Resource Function GetNaturalAromatic() Global
    Return GetResource("ResOrgRareAromatic_Natural")
EndFunction

Resource Function GetNaturalHallucinogen() Global
    Return GetResource("ResOrgRareHallucinogen_Natural")
EndFunction

Resource Function GetNaturalSedative() Global
    Return GetResource("ResOrgRareSedative_Natural")
EndFunction

Resource Function GetNaturalAntimicrobial() Global
    Return GetResource("ResOrgUncommonAntimicrobial_Natural")
EndFunction

Resource Function GetNaturalCosmetic() Global
    Return GetResource("ResOrgUncommonCosmetic_Natural")
EndFunction

Resource Function GetNaturalMembrane() Global
    Return GetResource("ResOrgUncommonMembrane_Natural")
EndFunction

Resource Function GetNaturalOrnamental() Global
    Return GetResource("ResOrgUncommonOrnamental_Natural")
EndFunction

Resource Function GetNaturalPigment() Global
    Return GetResource("ResOrgUncommonPigment_Natural")
EndFunction

Resource Function GetNaturalSpice() Global
    Return GetResource("ResOrgUncommonSpice_Natural")
EndFunction

Resource Function GetNaturalGastronomic() Global
    Return GetResource("ResOrgUniqueGastronomic_Natural")
EndFunction

Resource Function GetNaturalHighTensileSpidrion() Global
    Return GetResource("ResOrgUniqueHighTensileSpidrion_Natural")
EndFunction

Resource Function GetNaturalImmunostimulant() Global
    Return GetResource("ResOrgUniqueImmunostimulant_Natural")
EndFunction

Resource Function GetNaturalLuxuryTextile() Global
    Return GetResource("ResOrgUniqueLuxuryTextile_Natural")
EndFunction

Resource Function GetNaturalMemorySubstrate() Global
    Return GetResource("ResOrgUniqueMemorySubstrate_Natural")
EndFunction

Resource Function GetNaturalNeurologic() Global
    Return GetResource("ResOrgUniqueNeurologic_Natural")
EndFunction
Int Function PotionID(String asEditorID) Global
	If asEditorID == "MED_01_ENVResists_Airborne"
		Return 464
	EndIf
	If asEditorID == "MED_01_ENVResists_Corrosive"
		Return 424
	EndIf
	If asEditorID == "MED_01_ENVResists_Radiation"
		Return 416
	EndIf
	If asEditorID == "MED_01_ENVResists_Thermal"
		Return 448
	EndIf
	If asEditorID == "MED_01_FortfyCarry"
		Return 2736
	EndIf
	If asEditorID == "MED_01_GreenPoultice"
		Return 2708
	EndIf
	If asEditorID == "MED_01_NightEye"
		Return 2704
	EndIf
	If asEditorID == "MED_01_PoisonImmunity"
		Return 2755
	EndIf
	If asEditorID == "MED_01_RedPoultice"
		Return 2706
	EndIf
	If asEditorID == "MED_01_SunRegen"
		Return 2768
	EndIf
	If asEditorID == "MED_02_BluePoultice"
		Return 2710
	EndIf
	If asEditorID == "MED_02_ChemBooster"
		Return 2757
	EndIf
	If asEditorID == "MED_02_FortfyHealth"
		Return 2693
	EndIf
	If asEditorID == "MED_02_FortfyJump"
		Return 2695
	EndIf
	If asEditorID == "MED_02_FortfyOxygen"
		Return 2697
	EndIf
	If asEditorID == "MED_02_FortfyStarSpells"
		Return 3769
	EndIf
	If asEditorID == "MED_02_PreyPheremones"
		Return 2583
	EndIf
	If asEditorID == "MED_02_SlowTime"
		Return 2765
	EndIf
	If asEditorID == "MED_03_FortfyCarry"
		Return 400
	EndIf
	If asEditorID == "MED_03_FortfyMelee"
		Return 2714
	EndIf
	If asEditorID == "MED_03_FortfyResist"
		Return 2712
	EndIf
	If asEditorID == "MED_03_FortfySpeed"
		Return 3295
	EndIf
	If asEditorID == "MED_03_GreenPoultice"
		Return 4044
	EndIf
	If asEditorID == "MED_03_Invisibility"
		Return 2884
	EndIf
	If asEditorID == "MED_03_RedPoultice"
		Return 4046
	EndIf
	If asEditorID == "MED_03_Steady"
		Return 3036
	EndIf
	If asEditorID == "MED_04_BluePoultice"
		Return 4052
	EndIf
	If asEditorID == "MED_04_DetectLife"
		Return 3004
	EndIf
	If asEditorID == "MED_04_ENVResists"
		Return 2722
	EndIf
	If asEditorID == "MED_04_Esuna"
		Return 3778
	EndIf
	If asEditorID == "MED_04_PredatorPheremones"
		Return 2586
	EndIf
	If asEditorID == "MED_04_RedPoultice"
		Return 417
	EndIf
	If asEditorID == "MED_04_RedPoulticePlus"
		Return 440
	EndIf
	If asEditorID == "MED_04_Reflect"
		Return 420
	EndIf
	If asEditorID == "MED_04_Regen"
		Return 431
	EndIf
	If asEditorID == "MED_04_Rejuvinate"
		Return 4032
	EndIf
	If asEditorID == "MED_04_StopTime"
		Return 2771
	EndIf
	If asEditorID == "MED_04_ZeroG"
		Return 2787
	EndIf
	If asEditorID == "PSN_000_Parasite"
		Return 422
	EndIf
	If asEditorID == "PSN_000_Parasite2"
		Return 411
	EndIf
	If asEditorID == "PSN_000_Parasite2_Proxy"
		Return 433
	EndIf
	If asEditorID == "PSN_000_Parasite3"
		Return 407
	EndIf
	If asEditorID == "PSN_000_Parasite3_Proxy"
		Return 479
	EndIf
	If asEditorID == "PSN_000_Parasite_Proxy"
		Return 480
	EndIf
	If asEditorID == "PSN_000_Reanimate"
		Return 446
	EndIf
	If asEditorID == "PSN_000_Reanimate2"
		Return 427
	EndIf
	If asEditorID == "PSN_000_Reanimate2_Proxy"
		Return 405
	EndIf
	If asEditorID == "PSN_000_Reanimate_Proxy"
		Return 472
	EndIf
	Return PotionID_1(asEditorID)
EndFunction

Int Function PotionID_1(String asEditorID) Global
	If asEditorID == "PSN_01_Blur"
		Return 2122
	EndIf
	If asEditorID == "PSN_01_Blur_Proxy"
		Return 485
	EndIf
	If asEditorID == "PSN_01_Fear"
		Return 2116
	EndIf
	If asEditorID == "PSN_01_Fear_Proxy"
		Return 389
	EndIf
	If asEditorID == "PSN_01_Health"
		Return 2107
	EndIf
	If asEditorID == "PSN_01_Health_Proxy"
		Return 418
	EndIf
	If asEditorID == "PSN_01_Oxygen"
		Return 2119
	EndIf
	If asEditorID == "PSN_01_Oxygen_Proxy"
		Return 393
	EndIf
	If asEditorID == "PSN_01_Venom"
		Return 2981
	EndIf
	If asEditorID == "PSN_01_Venom_Proxy"
		Return 437
	EndIf
	If asEditorID == "PSN_01_WeaknessToPoison"
		Return 2229
	EndIf
	If asEditorID == "PSN_01_WeaknessToPoison_Proxy"
		Return 469
	EndIf
	If asEditorID == "PSN_02_Calm"
		Return 2115
	EndIf
	If asEditorID == "PSN_02_Calm_Proxy"
		Return 453
	EndIf
	If asEditorID == "PSN_02_Corrode"
		Return 2140
	EndIf
	If asEditorID == "PSN_02_Corrode_Proxy"
		Return 450
	EndIf
	If asEditorID == "PSN_02_EnergyResist"
		Return 2118
	EndIf
	If asEditorID == "PSN_02_EnergyResist_Proxy"
		Return 452
	EndIf
	If asEditorID == "PSN_02_Health"
		Return 2125
	EndIf
	If asEditorID == "PSN_02_HealthFast"
		Return 2126
	EndIf
	If asEditorID == "PSN_02_HealthFast_Proxy"
		Return 423
	EndIf
	If asEditorID == "PSN_02_Health_Proxy"
		Return 396
	EndIf
	If asEditorID == "PSN_02_Petrify"
		Return 2121
	EndIf
	If asEditorID == "PSN_02_Petrify_Proxy"
		Return 429
	EndIf
	If asEditorID == "PSN_02_Speed"
		Return 2120
	EndIf
	If asEditorID == "PSN_02_Speed_Proxy"
		Return 441
	EndIf
	If asEditorID == "PSN_02_Venom"
		Return 2983
	EndIf
	If asEditorID == "PSN_02_Venom_Proxy"
		Return 428
	EndIf
	If asEditorID == "PSN_03_Bleed"
		Return 2145
	EndIf
	If asEditorID == "PSN_03_Bleed_Proxy"
		Return 462
	EndIf
	If asEditorID == "PSN_03_Demi"
		Return 2143
	EndIf
	If asEditorID == "PSN_03_Demi_Proxy"
		Return 403
	EndIf
	If asEditorID == "PSN_03_Health"
		Return 2127
	EndIf
	If asEditorID == "PSN_03_HealthCold"
		Return 3236
	EndIf
	If asEditorID == "PSN_03_HealthCold_Proxy"
		Return 390
	EndIf
	If asEditorID == "PSN_03_HealthEXTND"
		Return 2129
	EndIf
	If asEditorID == "PSN_03_HealthEXTND_Proxy"
		Return 404
	EndIf
	If asEditorID == "PSN_03_HealthFire"
		Return 2138
	EndIf
	If asEditorID == "PSN_03_HealthFire_Proxy"
		Return 388
	EndIf
	If asEditorID == "PSN_03_HealthShock"
		Return 3222
	EndIf
	If asEditorID == "PSN_03_HealthShock_Proxy"
		Return 435
	EndIf
	If asEditorID == "PSN_03_Health_Proxy"
		Return 391
	EndIf
	If asEditorID == "PSN_03_NerveSensitivity"
		Return 2123
	EndIf
	If asEditorID == "PSN_03_NerveSensitivity_Proxy"
		Return 477
	EndIf
	If asEditorID == "PSN_03_Rage"
		Return 2111
	EndIf
	If asEditorID == "PSN_03_Rage_Proxy"
		Return 397
	EndIf
	If asEditorID == "PSN_03_Venom"
		Return 467
	EndIf
	If asEditorID == "PSN_03_Venom_Proxy"
		Return 474
	EndIf
	Return PotionID_2(asEditorID)
EndFunction

Int Function PotionID_2(String asEditorID) Global
	If asEditorID == "PSN_03_WeaknessToMagic"
		Return 3959
	EndIf
	If asEditorID == "PSN_03_WeaknessToMagic_Proxy"
		Return 442
	EndIf
	If asEditorID == "PSN_03_XenoHealth"
		Return 2112
	EndIf
	If asEditorID == "PSN_03_XenoHealth_Proxy"
		Return 436
	EndIf
	If asEditorID == "PSN_04_Control"
		Return 2608
	EndIf
	If asEditorID == "PSN_04_Control_Proxy"
		Return 483
	EndIf
	If asEditorID == "PSN_04_EMHealth"
		Return 432
	EndIf
	If asEditorID == "PSN_04_EMHealth_Proxy"
		Return 419
	EndIf
	If asEditorID == "PSN_04_Health"
		Return 2128
	EndIf
	If asEditorID == "PSN_04_HealthEXTND"
		Return 2646
	EndIf
	If asEditorID == "PSN_04_HealthEXTND_Proxy"
		Return 392
	EndIf
	If asEditorID == "PSN_04_HealthFast"
		Return 2130
	EndIf
	If asEditorID == "PSN_04_HealthFast_Proxy"
		Return 425
	EndIf
	If asEditorID == "PSN_04_Health_Proxy"
		Return 449
	EndIf
	If asEditorID == "PSN_04_HealthgEXTND"
		Return 2633
	EndIf
	If asEditorID == "PSN_04_HealthgEXTND_Proxy"
		Return 457
	EndIf
	If asEditorID == "PSN_04_ParalyzeScripted"
		Return 2190
	EndIf
	If asEditorID == "PSN_04_ParalyzeScripted_Proxy"
		Return 413
	EndIf
	If asEditorID == "PSN_04_Speed"
		Return 2238
	EndIf
	If asEditorID == "PSN_04_Speed_Proxy"
		Return 410
	EndIf
	If asEditorID == "PSN_04_Venom"
		Return 466
	EndIf
	If asEditorID == "PSN_04_Venom_Proxy"
		Return 455
	EndIf
	Return 0
EndFunction
Int Function ResourceID(String asEditorID) Global
	If asEditorID == "ResAlienEgg"
		Return 986
	EndIf
	If asEditorID == "ResOrgCommonFiber_Natural"
		Return 1005
	EndIf
	If asEditorID == "ResOrgCommonMetabolicAgent_Natural"
		Return 996
	EndIf
	If asEditorID == "ResOrgCommonNutrient_Natural"
		Return 988
	EndIf
	If asEditorID == "ResOrgCommonSealant_Natural"
		Return 997
	EndIf
	If asEditorID == "ResOrgCommonStructural_Natural"
		Return 983
	EndIf
	If asEditorID == "ResOrgCommonToxin_Natural"
		Return 981
	EndIf
	If asEditorID == "ResOrgExoticBiosuppressant_Natural"
		Return 975
	EndIf
	If asEditorID == "ResOrgExoticHypercatalyst_Natural"
		Return 980
	EndIf
	If asEditorID == "ResOrgExoticLubricant_Natural"
		Return 989
	EndIf
	If asEditorID == "ResOrgExoticPolymer_Natural"
		Return 992
	EndIf
	If asEditorID == "ResOrgExoticSolvent_Natural"
		Return 998
	EndIf
	If asEditorID == "ResOrgExoticStimulant_Natural"
		Return 974
	EndIf
	If asEditorID == "ResOrgRareAdhesive_Natural"
		Return 984
	EndIf
	If asEditorID == "ResOrgRareAminoAcids_Natural"
		Return 990
	EndIf
	If asEditorID == "ResOrgRareAnalgesic_Natural"
		Return 973
	EndIf
	If asEditorID == "ResOrgRareAromatic_Natural"
		Return 1004
	EndIf
	If asEditorID == "ResOrgRareHallucinogen_Natural"
		Return 995
	EndIf
	If asEditorID == "ResOrgRareSedative_Natural"
		Return 985
	EndIf
	If asEditorID == "ResOrgUncommonAntimicrobial_Natural"
		Return 991
	EndIf
	If asEditorID == "ResOrgUncommonCosmetic_Natural"
		Return 987
	EndIf
	If asEditorID == "ResOrgUncommonMembrane_Natural"
		Return 982
	EndIf
	If asEditorID == "ResOrgUncommonOrnamental_Natural"
		Return 1001
	EndIf
	If asEditorID == "ResOrgUncommonPigment_Natural"
		Return 999
	EndIf
	If asEditorID == "ResOrgUncommonSpice_Natural"
		Return 1003
	EndIf
	If asEditorID == "ResOrgUniqueGastronomic_Natural"
		Return 1000
	EndIf
	If asEditorID == "ResOrgUniqueHighTensileSpidrion_Natural"
		Return 978
	EndIf
	If asEditorID == "ResOrgUniqueImmunostimulant_Natural"
		Return 993
	EndIf
	If asEditorID == "ResOrgUniqueLuxuryTextile_Natural"
		Return 977
	EndIf
	If asEditorID == "ResOrgUniqueMemorySubstrate_Natural"
		Return 1002
	EndIf
	If asEditorID == "ResOrgUniqueNeurologic_Natural"
		Return 979
	EndIf
	If asEditorID == "ResPoison"
		Return 994
	EndIf
	If asEditorID == "ResPoultice"
		Return 976
	EndIf
	Return 0
EndFunction
Int Function HazardID(String asEditorID) Global
	If asEditorID == "PSN_Hazard_00_Force"
		Return 551
	EndIf
	If asEditorID == "PSN_Hazard_00_Light"
		Return 552
	EndIf
	If asEditorID == "PSN_Hazard_00_SmokeBlue"
		Return 553
	EndIf
	If asEditorID == "PSN_Hazard_00_SmokeCyan"
		Return 581
	EndIf
	If asEditorID == "PSN_Hazard_00_SmokeGreen"
		Return 565
	EndIf
	If asEditorID == "PSN_Hazard_00_SmokePink"
		Return 556
	EndIf
	If asEditorID == "PSN_Hazard_00_SmokePurple"
		Return 555
	EndIf
	If asEditorID == "PSN_Hazard_00_SmokeRed"
		Return 558
	EndIf
	If asEditorID == "PSN_Hazard_00_SmokeWhite"
		Return 549
	EndIf
	If asEditorID == "PSN_Hazard_00_SmokeYellow"
		Return 557
	EndIf
	If asEditorID == "PSN_Hazard_01_Blur"
		Return 579
	EndIf
	If asEditorID == "PSN_Hazard_01_Fear"
		Return 562
	EndIf
	If asEditorID == "PSN_Hazard_01_Health"
		Return 564
	EndIf
	If asEditorID == "PSN_Hazard_01_Oxygen"
		Return 559
	EndIf
	If asEditorID == "PSN_Hazard_01_Venom"
		Return 568
	EndIf
	If asEditorID == "PSN_Hazard_01_WeaknessToPoison"
		Return 569
	EndIf
	If asEditorID == "PSN_Hazard_02_Calm"
		Return 582
	EndIf
	If asEditorID == "PSN_Hazard_02_Corrode"
		Return 570
	EndIf
	If asEditorID == "PSN_Hazard_02_Health"
		Return 585
	EndIf
	If asEditorID == "PSN_Hazard_02_HealthFast"
		Return 571
	EndIf
	If asEditorID == "PSN_Hazard_02_Petrify"
		Return 572
	EndIf
	If asEditorID == "PSN_Hazard_02_Speed"
		Return 574
	EndIf
	If asEditorID == "PSN_Hazard_02_Venom"
		Return 567
	EndIf
	If asEditorID == "PSN_Hazard_02_WeaknessToEnergy"
		Return 575
	EndIf
	If asEditorID == "PSN_Hazard_03_Bleed"
		Return 576
	EndIf
	If asEditorID == "PSN_Hazard_03_Demi"
		Return 577
	EndIf
	If asEditorID == "PSN_Hazard_03_Health"
		Return 578
	EndIf
	If asEditorID == "PSN_Hazard_03_HealthCold"
		Return 547
	EndIf
	If asEditorID == "PSN_Hazard_03_HealthEXTND"
		Return 580
	EndIf
	If asEditorID == "PSN_Hazard_03_HealthFire"
		Return 583
	EndIf
	If asEditorID == "PSN_Hazard_03_HealthShock"
		Return 584
	EndIf
	If asEditorID == "PSN_Hazard_03_NerveSensitivity"
		Return 566
	EndIf
	If asEditorID == "PSN_Hazard_03_Rage"
		Return 542
	EndIf
	If asEditorID == "PSN_Hazard_03_WeaknessToMagic"
		Return 548
	EndIf
	If asEditorID == "PSN_Hazard_03_Xenohealth"
		Return 543
	EndIf
	If asEditorID == "PSN_Hazard_04_Control"
		Return 544
	EndIf
	If asEditorID == "PSN_Hazard_04_EMHealth"
		Return 545
	EndIf
	If asEditorID == "PSN_Hazard_04_Health"
		Return 546
	EndIf
	If asEditorID == "PSN_Hazard_04_HealthDoom"
		Return 573
	EndIf
	If asEditorID == "PSN_Hazard_04_HealthEXTND"
		Return 560
	EndIf
	If asEditorID == "PSN_Hazard_04_HealthFast"
		Return 561
	EndIf
	If asEditorID == "PSN_Hazard_04_Paralyze"
		Return 563
	EndIf
	If asEditorID == "PSN_Hazard_04_Speed"
		Return 554
	EndIf
	Return 0
EndFunction
