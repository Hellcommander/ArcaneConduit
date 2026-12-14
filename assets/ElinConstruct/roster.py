"""EDID suffix, displayed name, first of three local records and provisional health."""
models=[('ElinAnimatedConstruct','Animated Construct',0xfe000818,490),
        ('ElinDeathKnight','Death Knight',0xfe00081b,540),
        ('ElinSkeletonWarrior','Skeleton Warrior',0xfe00081e,320),
        ('ElinCrystalSkeleton','Crystal Skeleton',0xfe000821,390),
        ('ElinGhoul','Ghoul',0xfe000824,350),
        ('ElinLesserDemon','Lesser Demon',0xfe000827,410),
        ('ElinBoneGolem','Bone Golem',0xfe00082a,560),
        ('ElinBoneSpecterGolem','Bone Specter Golem',0xfe00082d,470),
        ('ElinDreamGuardian','Dream Guardian',0xfe000830,435),
        ('ElinShadowWraith','Shadow Wraith',0xfe000833,325),
        ('ElinStoneWraith','Stone Wraith',0xfe000836,465),
        ('ElinBloodThrall','Blood Thrall',0xfe000839,365)]
models.append(('ElinFireElemental','Fire Elemental',0xfe00083c,390))
models.append(('ElinSpiritGuide','Spirit Guide',0xfe00083f,295))
models.append(('ElinEchoSpirit','Echo Spirit',0xfe000842,355))
models.append(('ElinHolographicDecoy','Holographic Decoy',0xfe000875,180))
names=[row[0] for row in models]
routes=[
    ('AnimatedConstruct','MagitechMechBiped','.70f','ElinAnimatedConstruct','1.f'),
    ('SummonDeathKnight','BoneGardenReclaimer','.92f','ElinDeathKnight','1.f'),
    ('RaiseSkeleton','BoneGardenReclaimer','.68f','ElinSkeletonWarrior','.85f'),
    ('SummonSkeleton','BoneGardenReclaimer','.68f','ElinSkeletonWarrior','.85f'),
    ('SkeletonWarrior','BoneGardenReclaimer','.68f','ElinSkeletonWarrior','.92f'),
    ('CrystalSkeleton','BoneGardenReclaimer','.68f','ElinCrystalSkeleton','.90f'),
    ('AnimateDead','BoneGardenReclaimer','.68f','ElinGhoul','.85f'),
    ('RaiseGhoul','BoneGardenReclaimer','.68f','ElinGhoul','.90f'),
    ('SummonLesserDemon','MycohydraStrider','.62f','ElinLesserDemon','.78f'),
    ('CallBoneGolem','BoneGardenReclaimer','.92f','ElinBoneGolem','1.f'),
    ('BoneSpecterGolem','BoneGardenReclaimer','.92f','ElinBoneSpecterGolem','.94f')]
routes.extend([
    ('DreamGuardian', 'MagitechMechShardwright', '.63f', 'ElinDreamGuardian', '1.f'),
    ('ShadowWraith', 'HydromeycelMistCrawler', '.62f', 'ElinShadowWraith', '.9f'),
    ('BindWraith', 'HydromeycelMistCrawler', '.62f', 'ElinShadowWraith', '.85f'),
    ('SummonWraith', 'HydromeycelMistCrawler', '.62f', 'ElinShadowWraith', '.95f'),
    ('StoneWraith', 'HydromeycelMistCrawler', '.62f', 'ElinStoneWraith', '.96f'),
    ('BloodThrall', 'BoneGardenReclaimer', '.74f', 'ElinBloodThrall', '.92f'),
    ('SummonBloodServant', 'BoneGardenReclaimer', '.74f', 'ElinBloodThrall', '.84f')])
routes.append(('SummonElemental','FogWispSporeling','1.0f','ElinFireElemental','1.f'))
routes.append(('SpiritGuide','FogWispSporeling','1.0f','ElinSpiritGuide','.82f'))
routes.append(('SpiritCall','FogWispSporeling','1.0f','ElinEchoSpirit','.93f'))
routes.append(('HolographicDecoy','FogWispSporeling','.74f','ElinHolographicDecoy','.83f'))
assert {row[3] for row in routes}==set(names)
