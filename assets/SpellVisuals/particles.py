"""Author two native sprite systems per spell using the local mod's emitter layout."""
from routes import root,out,entries,ini
import psfx_encode as pe, psfx_decode as pd
import csv,json,math,random,struct,zlib,hashlib,sys
folder=out/'Particles/ArcaneConduit/Runes'
template=root/'Data/Particles/ArcaneConduit/moon_dust_plume.psfx'
def paths(tag):
    return [fr'particles\arcaneconduit\runes\{tag}_{stage}.psfx' for stage in ('onset','body')]
# Half-spread X/Y, vertical speed interval, vertical acceleration, life, scale, stretch.
profiles={
 'spray':(1.65,1.65,1.2,3.4,-7.5,.74,.16,True),
 'sheet':(2.6,.45,1.4,3.3,-6,.87,.22,True),
 'fall':(.72,.44,-2.3,-.95,-4,.54,.20,True),
 'jet':(.28,.25,1.6,3.5,-3,.55,.14,True),
 'fog':(1.04,.85,.12,.45,.08,1.42,.52,False),
 'steam':(.75,.78,.35,1.18,.4,1.03,.39,False),
 'ice':(1.08,1.1,.46,1.72,-4.3,.65,.14,False),
 'eddy':(1.5,1.45,-.12,.38,.38,.77,.17,True),
 'spark':(1.4,1.5,-.8,1.68,-1.4,.31,.086,True),
 'fire':(.6,.63,.5,1.55,.82,.78,.21,True),
 'halo':(.9,.92,-.13,.16,.18,.99,.14,False),
 'dust':(.52,.55,.13,.87,.11,1.17,.18,False),
 'shards':(1.16,.83,.43,1.84,-3.35,.66,.125,True),
 'veil':(.73,.74,-.63,.95,-.01,.84,.25,False),
 'pulse':(1.09,1.15,-.86,.91,0,.60,.13,True)}
water=dict(WaterSplash='spray',WaterBolt='spray',WaterJet='jet',SplashStep='spray',
 GeyserBurst='jet',Waterfall='fall',Icefall='fall',Undertow='eddy',WaterVortex='eddy',
 WhirlpoolBlast='eddy',TidalWave='sheet',Deluge='fall',Mistform='fog',BrineSkin='halo',
 Riptide='sheet',SummonWaterElemental='spray',FlashFreeze='ice',IceLance='ice',
 FogBank='fog',SteamBurst='steam')
themes={name:p for p,names in {
 'dust':'leaf mend thorn', 'veil':'eclipse gate shield cage', 'pulse':'prism dart star sun',
 'spark':'arc drone', 'fire':'flame', 'halo':'clock orbit compass rune gear',
 'ice':'frost', 'shards':'blade', 'eddy':'helix gale', 'spray':'tide'}.items() for name in names.split()}
def tune(job,phase):
    key=job['id']
    p=water.get(key,themes[job['group']])
    rng=random.Random(job['seed']*2+phase)
    x,y,low,high,g,life,size,stretch=profiles[p]
    impulse=phase==0
    spread=rng.uniform(.85,1.14)*(1.32 if impulse else .68)
    duration=rng.uniform(.14,.24) if impulse else 1.
    rate=rng.uniform(29,40) if impulse else rng.uniform(4.2,8.6)
    life*=rng.uniform(.89,1.08)*(.65 if impulse else 1)
    size*=rng.uniform(.9,1.14)*(1.16 if impulse else .82)
    alpha=(.45 if impulse else .24)*(.49 if p in ('fog','steam','veil') else 1)
    rgb=job['color']
    if key in water:rgb=(.32,.81,1.) if p not in ('ice','steam','fog') else (.75,.95,1.)
    start=[v+(1-v)*(.55 if impulse else .15) for v in rgb]+[alpha]
    finish=[v*.69 for v in rgb]+[0.]
    offset=[0.,0.,1.55 if p=='fall' else (.43 if p in ('halo','veil','pulse') else .04)]
    return dict(theme=p,rate=rate,life=life,gravity=g,duration=duration,loop=not impulse,
        scale=size,stretch=stretch,low=[-x*spread,-y*spread,low],high=[x*spread,y*spread,high],
        start=start,finish=finish,offset=offset,limit=min(16,math.ceil(rate*min(duration,life))+2))
def author(tree,decoder,tag,params):
    p=params
    data=tree['Data']
    data.update(Duration=p['duration'],Looping=p['loop'],UsePrewarm=False)
    full=data['EmitterA']['Data'][0]['Data']
    constants={}
    def write(node,value):
        d=node['Data']
        if isinstance(value,list):
            d['Constant']['Data'].update(zip('xyzw',value))
            raw=struct.pack('<'+'f'*len(value),*value)
        else:
            d['Constant']=value
            raw=struct.pack('<?' if type(value)==bool else '<I' if type(value)==int else '<f',value)
        constants[d['UID']]=raw
    for item in pe._iter_ops(full):
        op=item['Data'].get('DisplayName')
        if not op:continue
        v=pe._op_param_data(item)
        if op=='Random Lifetime':
            write(v['Minimum'],p['life']*.6);write(v['Maximum'],p['life'])
        elif op=='Random Velocity':
            write(v['Minimum'],p['low']);write(v['Maximum'],p['high'])
        elif op=='Set Scale':write(v['A'],p['scale'])
        elif op=='Stretch particles':write(v['A'],p['stretch'])
        elif op=='VectorFloatScale':write(v['Float'],.15)
        elif op=='Set color':
            write(v['Color'],p['start']);write(v['ColorAsInt'],pe._color_as_int(p['start']))
        elif op=='ColorColorBlend':
            for k,color in [('ColorA',p['start']),('ColorB',p['finish'])]:
                write(v[k],color);write(v[k+'AsInt'],pe._color_as_int(color))
    assert len(constants)==13,len(constants)
    for key in ('MinimalEmitterA','EmitterA'):
        ed=data[key]['Data'][0]['Data']
        ed['EndTime']=p['duration']
        for blk in pe._iter_emitter_blocks(ed):
            blk.update(SpawnRate=p['rate'],MaxParticles=p['limit'],UsedMaxParticles=p['limit'],
                       ComputedMaxParticles=p['limit'],UseAutoComputedMaxParticles=False,
                       EmitterHashName=tag,EmitterHash=zlib.crc32(tag.encode()))
            pe._set_xyz(blk['Gravity'],[0.,0.,p['gravity']])
            pe._set_xyz(blk['Position'],p['offset'])
        for uid,raw in constants.items():pe._sync_param_buffer(ed,uid,raw)
    blob=pe.encode_tree(tree,decoder)
    check,rd=pd.decode_blob(blob)
    assert not check['_meta']['errors'] and not check['_meta']['leftover_chunks']
    assert pe.encode_tree(check,rd)==blob
    for key in ('MinimalEmitterA','EmitterA'):
        m=check['Data'][key]['Data'][0]['Data']['MinimalInfo']['Data']
        assert m['UsedMaxParticles']==p['limit'] and m['EmitterHashName']==tag
        buffers={q['Key']:bytes(x%256 for x in q['Value']['Data']['Buffer']['Data']) for q in m['OperationUIDToParameterSetInfo']['Data']}
        for uid,raw in constants.items():
            if uid not in (279,286,287):assert buffers[uid].startswith(raw),uid
    return blob
if __name__=='__main__':
    folder.mkdir(parents=True,exist_ok=True)
    tree,decoder=pd.decode_blob(template.read_bytes())
    ids={k for _,k,h in entries(ini.read_bytes().splitlines())}
    rows=[]; hashes=set()
    for job in json.loads((out/'jobs.json').read_text()):
        if job.get('hazard') or job['id'] not in ids:continue
        for phase,path in enumerate(paths(job['tag'])):
            p=tune(job,phase)
            blob=author(tree,decoder,path.split('\\')[-1].split('.')[0],p)
            digest=hashlib.sha256(blob).hexdigest()
            assert digest not in hashes
            hashes.add(digest)
            (out/path).write_bytes(blob)
            rows.append([job['id'],path,p['theme'],p['loop'],round(p['rate'],2),round(p['life'],3),p['limit'],digest])
        if '--sample' in sys.argv:break
    print(len(rows),'validated native particle systems')
    if '--sample' not in sys.argv:
        assert len(rows)==2*len(ids)
        with (out/'particle-audit.csv').open('w',newline='') as f:
            w=csv.writer(f);w.writerow(['Spell','System','Motion','Loop','Rate','Max life','Cap','SHA256']);w.writerows(rows)
