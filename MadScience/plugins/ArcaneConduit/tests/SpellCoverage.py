"""Audit the installed Conduit catalog. Use --write to refresh source bindings and the CSV.
The checks compare SPEL/KWDA, the installed INI and Flux profiles, and C++ dispatch.
They cannot substitute for an in-game FX or target test.
"""
from pathlib import Path
import collections as co,json,re,sys,csv,io
here=Path(__file__).resolve().parent
base=here.parents[4]
sys.path[:0]=[str(base),str(base/'ArcaneConduit/tools')]
import sfplugin as sf
d=json.loads((base/'ArcaneConduit/spells/catalog.json').read_text(encoding='utf8'))
s=d['spells']
profile=base/'Data/SFSE/Plugins/MadScience/ImportedSpellProfiles.json'
e=json.loads(profile.read_text(encoding='utf8'))

import struct
records=list(sf.iter_records(base/'Data/ArcaneConduit.esm',{b'SPEL',b'KYWD'}))
keys={r.form_id:r.editor_id for r in records if r.signature==b'KYWD'}
kw={r.editor_id:[keys.get(i,'?') for i, in struct.iter_unpack('<I',r.sub(b'KWDA') or b'')] for r in records if r.signature==b'SPEL'}
ini=(base/'Data/SFSE/Plugins/ArcaneConduit.ini').read_text(encoding='utf8',errors='replace').split('[Spells]\n')[-1].split('\n[')[0]
rows={line.split('=',1)[1].split('|')[0]:line.split('=')[0] for line in ini.splitlines() if '=' in line and not line.startswith(';')}
cat={'Arc_Spell_'+x['id']:x for x in s}


src=here.parent/'src'
t=(src/'Targeting.cpp').read_text(errors='replace')
h=(src/'Targeting.h').read_text(errors='replace')
sp=(src/'Spells.cpp').read_text(errors='replace')
forms=dict(re.findall(r'(k\w+Keyword)\s*=\s*"([^"]+)"',h))
bodies={n:b for n,b in re.findall(r'bool Is(\w+)Spell\(RE::SpellItem\* a_spell\)\s*\{(.*?)\n\s*\}',t,re.S)}
def tags(n):
 if n=='Field':return tags('Well')|{'Arc_Behavior_Field'}
 if n=='Sway':return tags('Frenzy')|tags('Calm')
 if n in ('Flight','Wave'):
  q=t.split('bool Is'+n+'Spell(')[1].split('return a_spell &&')[1].split(';')[0]
 else:q=bodies.get(n,'')
 return {forms[x] for x in re.findall(r'HasKeywordString\((k\w+Keyword)\)',q)}
# Match dispatch branches only. Field also checks IsWellSpell inside its body.
dispatch=re.findall(r'\bif\s*\(Targeting::Is(\w+)Spell\(primary\)',sp.split('else if (!nova && Targeting::IsDeliverySpell(primary))')[1].split('} else if (!nova)')[0])
gated=set(re.findall(r'Is(\w+)Spell\(',t.split('bool IsDeliverySpell(')[1].split('}')[0]))
matches={k:[n for n in dispatch if tags(n)&set(kw[k]) or (n in ['ConductorStream','Voltspike','ArcingBolt','Frostwall'] and k=='Arc_Spell_'+n)] for k in rows}

assert rows.keys()==cat.keys() and rows.keys() <= kw.keys()
assert set(dispatch)==gated,(set(dispatch)-gated,gated-set(dispatch))
assert {k for k,v in cat.items() if 'flux' in v['behaviors']}==set(e)
for k,v in cat.items():
    expected={d['behaviors'][n]['keyword'] for n in v['behaviors']}
    assert expected==set(kw[k])-{'Arc_Rune'},(k,expected,kw[k])

rules=here.parent/'behaviours.json'
config=json.loads(rules.read_text(encoding='utf8'))
# Keep overrides separate from generated Flux data so a profile rebuild is safe.
modes={}
for mode,names in {
    'summon': 'RaiseSkeleton AnimateDead SpiritCall SkeletonWarrior BloodThrall DeployTurret ScannerDrone HolographicDecoy SummonFireWisp SummonStormWisp SummonLightningChargedDragonfly SummonShadowWisp SummonPrismaticWisp SummonWolf SummonBear SummonBloodServant RaiseGhoul SummonSkeleton SummonElemental SpiritGuide WispScout EliteWispScout',
    'repair': 'BardicHealingMelody BardicRegenHymn BloodTransfusion RepairGolem RepairBot ChannelLight NatureSHealing Regeneration Lifebloom SummonLightWisp',
    'field': 'BoneStorm CallStorm IceStorm DeployTrap PoisonIvy WhirlpoolCall RuneOfFrost RuneOfLightning StoneWall StratumWall Terraform FrostBarrier',
    'cloak': 'BloodRage Overclock StormWolf GhostForm GoldSkin DragonForm MinorWildshape MajorWildshape UndeadFortitude',
}.items():
    for name in names.split():
        k='Arc_Spell_Flux'+name
        assert k in e and k not in modes,k
        if e[k]['mode']!=mode:modes[k]=mode
config['fluxModes']=dict(sorted(modes.items()))
modes={k:modes.get(k,v['mode']) for k,v in e.items()}
def resolve(k,owner,b):
    if owner=='Flux':
        mode=modes[k]
        if mode in ('ward','cloak','repair'):return 'self'
        if mode in ('field','summon','bloom'):return 'place'
        if mode=='beam':return 'channel'
        if mode=='breath':return 'tap'
        assert mode=='bolt'
    if 'self' in b or owner in 'Ward Cloak Prism Boost TacticsDash CellG Air Imbue SlowTime'.split():return 'self'
    if owner in 'Field Well Frostwall Portal Glyph WatchRune Lattice Stake Lane'.split():return 'place'
    if k in ('Arc_Spell_OptMainspringTrap','Arc_Spell_OptUmbraPool'):return 'place'
    if owner=='Device':return 'tap' if 'drone' in b else 'place'
    if owner in 'DragonBreath FlameLance ConductorStream ElectricCharge NeedleShower VineOrb Shrinkwarp Flora'.split():return 'channel'
    if owner=='Wave':return 'tap' if 'pulse' in b else 'channel'
    if owner in 'Flight SteamCone Repair BreachMark TracerNet CryoCrust PilotSeal Horology Umbra'.split():return 'tap'
    if owner in reactions or (owner=='Sway' and 'frenzy' in b):return 'tap'
    # School timing is retained for conventional taps and charges. A school
    # alone cannot turn an offensive bolt into a self hit or a floor marker.
    return 'charge' if config['schools'][cat[k]['school']]['kind']=='charge' else 'tap'

reactions={'Storm','MiniTwister','ElectricOrb','CatchProjectile','ReflectEnergy','BurgeoningGrowth'}
table=co.defaultdict(list)
summary=co.Counter()
out=io.StringIO(newline='')
writer=csv.writer(out,lineterminator='\n')
writer.writerow(['Spell','EditorID','School','Slot','Primary handler','Flux mode','Input','Role','Keywords','Other matching handlers'])
for k in sorted(rows):
    v=cat[k]
    b=v['behaviors']
    options=list(dict.fromkeys(matches[k]))
    owner=options[0] if options else 'Direct'
    role='delivery'
    if owner in reactions or (owner=='Sway' and 'frenzy' in b):role='trigger only'
    elif 'self' in b:role='caster'
    elif owner=='Direct':role='bolt or payload'
    elif owner in ('TracerNet','BreachMark','CryoCrust'):role='payload'
    kind=resolve(k,owner,b)
    table[kind].append(k)
    actual=kind
    summary[actual]+=1
    writer.writerow([rows[k],k,v['school'],v.get('slot',v.get('magitech_kind','')),owner,modes.get(k,''),actual,role,' '.join(b),' '.join(options[1:])])
config['catalog']=dict(sorted(table.items()))
config['_about']='Input by primary delivery. Self and held deliveries retain control. Spell overrides precede catalog defaults. School entries tune charge timing. Run tests/SpellCoverage.py --write after changing the catalog or dispatch. Flux mode overrides leave the original generated profiles intact.'
report=here/'SpellCoverage.csv'
if '--write' in sys.argv:
    rules.write_text(json.dumps(config,indent=2)+'\n',encoding='utf8')
    report.write_text(out.getvalue(),encoding='utf-8-sig')
else:
    assert json.loads(rules.read_text(encoding='utf8'))==config,'Regenerate bindings'
    assert report.read_text(encoding='utf-8-sig')==out.getvalue(),'Regenerate report'
    if '--installed' in sys.argv:
        assert json.loads((base/'Data/SFSE/Plugins/ArcaneConduit/behaviours.json').read_text(encoding='utf8'))==config
print(len(rows),'spells,',len(e),'Flux profiles,',len(gated),'dispatch predicates,',summary)
print('Overrides',co.Counter(config['fluxModes'].values()))


# Deploy Turret keeps its two-pull summon binding but uses a device slot.
deploy='Arc_Spell_FluxDeployTurret'
turrets={k for k in rows if 'Arc_Behavior_Turret' in kw[k]} | {deploy}
spirits={k for k,v in modes.items() if v=='summon'}-turrets
audit={r['EditorID']:r for r in csv.DictReader(io.StringIO(out.getvalue()))}
assert modes[deploy]=='summon' and all(audit[k]['Input']=='place' for k in turrets|spirits)
assert all(audit[k]['Primary handler']=='Device' for k in turrets-{deploy})
assert all(audit[k]['Primary handler']=='Flux' for k in spirits|{deploy})
assert {'Arc_Spell_FluxSummonWolf','Arc_Spell_FluxSummonBear'} <= spirits
print(len(spirits),'Flux spirit placements,',len(turrets),'turret placements')
