from pathlib import Path
from roster import names
import sys
choices={'--bone':'BoneGolem','--specter':'BoneSpecterGolem','--crystal':'CrystalSkeleton','--skeleton':'SkeletonWarrior','--knight':'DeathKnight','--ghoul':'Ghoul','--demon':'LesserDemon'}
choices.update({'--dream':'DreamGuardian','--shadow':'ShadowWraith','--stonewraith':'StoneWraith','--blood':'BloodThrall'})
choices['--fireelemental']='FireElemental'
choices['--spiritguide']='SpiritGuide'
choices['--echospirit']='EchoSpirit'
choices['--decoy']='HolographicDecoy'
flags=[k for k in choices if k in sys.argv]
if len(flags)>1:raise ValueError(flags)
stem=choices[flags[0]] if flags else 'Construct'
model='Flux'+stem if flags else 'FluxAnimatedConstruct'
assert model in names
knight=stem=='DeathKnight'
skeletal=stem in ('BoneGolem','BoneSpecterGolem','SkeletonWarrior','CrystalSkeleton')
organic=stem in ('Ghoul','LesserDemon','BloodThrall','ShadowWraith','FireElemental','SpiritGuide','EchoSpirit')
