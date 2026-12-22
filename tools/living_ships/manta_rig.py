def belly(x,y,z,variant=""):
    # Ease the ventral surface down under the helm, preserving the dorsal skin.
    def smooth(t):
        t=max(0.,min(1.,t))
        return t*t*(3.-2.*t)
    if variant=='Scout':
        return .84*smooth((2.-abs(x))/1.1)*smooth((y-.15)/1.2)*smooth((5.45-y)/1.2)*smooth((.1-z)/1.1)
    if variant:
        return 0.
    return .86*smooth((2.2-abs(x))/1.25)*smooth((y-3.8)/1.7)*smooth((9.8-y)/1.35)*smooth((2.9-z)/.85)


def fit_rift(spec):
    # The original lobe tips lie several metres beyond the actual leading edge.
    for bone in spec['bones']:
        if bone['name'].startswith('Cephalic_'):
            side=-1 if bone['name'].endswith('_L') else 1
            bone['tail']=[side*2.85,7.47,-.46]

def weight_rift(o,lift):
    # Taper influence into the head, leaving the central bridge untouched.
    for side in ('L','R'):
        name='Cephalic_'+side
        group=o.vertex_groups.get(name) or o.vertex_groups.new(name=name)
        tip=(-2.83,7.49,-.52) if side=='L' else (2.87,7.46,-.41)
        for v in o.data.vertices:
            x,y,z=v.co
            d=((x+tip[0])**2+(y+tip[1])**2+(z-lift-tip[2])**2)**.5
            if d>=1.45:continue
            t=1.-d/1.45
            w=.92*t*t*(3.-2.*t)
            for influence in v.groups:
                if influence.group!=group.index:influence.weight*=1.-w
            group.add([v.index],w,'REPLACE')
