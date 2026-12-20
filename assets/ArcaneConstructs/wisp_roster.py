# Spell suffix, body suffix, name, first local record, health, actor scale.
wisps=[
 ('SummonFireWisp','FireWisp','Fire Wisp',0x860,105,'.81f'),
 ('SummonStormWisp','StormWisp','Storm Wisp',0x863,110,'.84f'),
 ('SummonShadowWisp','ShadowWisp','Shadow Wisp',0x866,100,'.80f'),
 ('SummonPrismaticWisp','PrismaticWisp','Prismatic Wisp',0x869,150,'.94f'),
 ('WispScout','ScoutWisp','Wisp Scout',0x86c,85,'.68f'),
 ('EliteWispScout','EliteScoutWisp','Elite Wisp Scout',0x86f,130,'.85f')]
wisps.append(('ScannerDrone','ScannerDrone','Scanner Drone',0x872,125,'.92f'))
wisps.append(('SummonFamiliar','Familiar','Moonwing Familiar',0x878,95,'.68f'))
wisp_names=['Flux'+w[1] for w in wisps]
wisp_routes=[(a,'ThornquillRat','.62f','Flux'+b,f) if a=='SummonFamiliar' else (a,'FogWispSporeling','.74f','Flux'+b,f) for a,b,_,_,_,f in wisps]
