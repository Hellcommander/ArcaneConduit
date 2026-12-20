"""EDID suffix, displayed name, first of three local records and provisional health."""
models=[('FluxAnimatedConstruct','Animated Construct',0xfe000818,490),
        ('FluxDeathKnight','Death Knight',0xfe00081b,540),
        ('FluxSkeletonWarrior','Skeleton Warrior',0xfe00081e,320),
        ('FluxCrystalSkeleton','Crystal Skeleton',0xfe000821,390),
        ('FluxGhoul','Ghoul',0xfe000824,350),
        ('FluxLesserDemon','Lesser Demon',0xfe000827,410),
        ('FluxBoneGolem','Bone Golem',0xfe00082a,560),
        ('FluxBoneSpecterGolem','Bone Specter Golem',0xfe00082d,470),
        ('FluxDreamGuardian','Dream Guardian',0xfe000830,435),
        ('FluxShadowWraith','Shadow Wraith',0xfe000833,325),
        ('FluxStoneWraith','Stone Wraith',0xfe000836,465),
        ('FluxBloodThrall','Blood Thrall',0xfe000839,365)]
models.append(('FluxFireElemental','Fire Elemental',0xfe00083c,390))
models.append(('FluxSpiritGuide','Spirit Guide',0xfe00083f,295))
models.append(('FluxEchoSpirit','Echo Spirit',0xfe000842,355))
models.append(('FluxHolographicDecoy','Holographic Decoy',0xfe000875,180))
names=[row[0] for row in models]
routes=[
    ('AnimatedConstruct','MagitechMechBiped','.70f','FluxAnimatedConstruct','1.f'),
    ('SummonDeathKnight','BoneGardenReclaimer','.92f','FluxDeathKnight','1.f'),
    ('RaiseSkeleton','BoneGardenReclaimer','.68f','FluxSkeletonWarrior','.85f'),
    ('SummonSkeleton','BoneGardenReclaimer','.68f','FluxSkeletonWarrior','.85f'),
    ('SkeletonWarrior','BoneGardenReclaimer','.68f','FluxSkeletonWarrior','.92f'),
    ('CrystalSkeleton','BoneGardenReclaimer','.68f','FluxCrystalSkeleton','.90f'),
    ('AnimateDead','BoneGardenReclaimer','.68f','FluxGhoul','.85f'),
    ('RaiseGhoul','BoneGardenReclaimer','.68f','FluxGhoul','.90f'),
    ('SummonLesserDemon','MycohydraStrider','.62f','FluxLesserDemon','.78f'),
    ('CallBoneGolem','BoneGardenReclaimer','.92f','FluxBoneGolem','1.f'),
    ('BoneSpecterGolem','BoneGardenReclaimer','.92f','FluxBoneSpecterGolem','.94f')]
routes.extend([
    ('DreamGuardian', 'MagitechMechShardwright', '.63f', 'FluxDreamGuardian', '1.f'),
    ('ShadowWraith', 'HydromeycelMistCrawler', '.62f', 'FluxShadowWraith', '.9f'),
    ('BindWraith', 'HydromeycelMistCrawler', '.62f', 'FluxShadowWraith', '.85f'),
    ('SummonWraith', 'HydromeycelMistCrawler', '.62f', 'FluxShadowWraith', '.95f'),
    ('StoneWraith', 'HydromeycelMistCrawler', '.62f', 'FluxStoneWraith', '.96f'),
    ('BloodThrall', 'BoneGardenReclaimer', '.74f', 'FluxBloodThrall', '.92f'),
    ('SummonBloodServant', 'BoneGardenReclaimer', '.74f', 'FluxBloodThrall', '.84f')])
routes.append(('SummonElemental','FogWispSporeling','1.0f','FluxFireElemental','1.f'))
routes.append(('SpiritGuide','FogWispSporeling','1.0f','FluxSpiritGuide','.82f'))
routes.append(('SpiritCall','FogWispSporeling','1.0f','FluxEchoSpirit','.93f'))
routes.append(('HolographicDecoy','FogWispSporeling','.74f','FluxHolographicDecoy','.83f'))
assert {row[3] for row in routes}==set(names)
