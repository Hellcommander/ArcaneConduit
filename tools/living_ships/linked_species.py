"""Source sections, deck and seat coordinates shared by Blender and staging."""
import json
from pathlib import Path

OUTPUT = Path(__file__).resolve().parent / 'output'

class Species:
    @classmethod
    def from_args(cls,args):
        return cls(*(flag in args for flag in ('--whale','--leviathan','--ceratotitan','--ram','--scythe','--manta','--scout','--guardian','--rift')))

    def __init__(self, whale=False, leviathan=False, ceratotitan=False, ram=False, scythe=False, manta=False,
                 scout=False, guardian=False, rift=False):
        self.variant='Scout' if scout else 'Guardian' if guardian else 'Rift' if rift else ''
        self.manta=manta or bool(self.variant)
        self.manta_crew=guardian or rift
        self.horn=ram or scythe
        self.scythe=scythe
        self.center=0.
        self.ceratotitan=ceratotitan
        if sum((whale,leviathan,ceratotitan,ram,scythe,manta,scout,guardian,rift))>1:
            raise ValueError("Choose a single species")
        self.leviathan=leviathan
        self.whale = whale
        self.name = 'Whale' if whale else 'Dragon'
        self.actor = 'Living' + self.name
        self.hull = 'scSpaceWhale' if whale else 'scBiometalDragon'
        self.lift = 9.65 if whale else 14.15
        self.height = 8.0 if whale else 10.65
        self.helm = 14.1 if whale else 21.
        self.port = 12. if whale else 17.
        self.panels = ([(3.5,0,4),(2.8,4,7),(2.,7,11),(1.,11,14.6)] if whale else
                       [(4.5,-3,4),(2.5,4,12),(2.,12,17),(1.,17,21.8)])
        self.anchors = {'Mount_LandingRamp':[-self.port,3.,0.],
                        'Mount_PilotSeat':[0.,self.helm,self.height+.05],
                        'Mount_KittenPerch_Cockpit':[.78,self.helm-.35,self.height+.6]}
        self.sections = [self.hull,self.hull+'Segment',self.hull+('Fluke' if whale else 'Tail')]
        if leviathan:
            self.name='Leviathan'
            self.actor='LivingLeviathan'
            self.hull='scLeviathanBase'
            self.lift=11.65
            self.height=16.65
            self.helm=8.95
            self.sections=[self.hull,'scLeviathanSegment']
            self.panels=[(3.5,-2.7,2.1)]
            self.anchors={'Mount_LandingRamp':[3.45,-20.52,0.],
                          'Mount_PilotSeat':[.2,self.helm,16.7],
                          'Mount_KittenPerch_Cockpit':[.54,8.45,17.25],
                          'Mount_KittenPerch_01':[.52,4.8,17.25],
                          'Mount_KittenPerch_02':[13.65,-19.25,4.85],
                          'Mount_Hatch_Main':[12.65,-19.15,4.12]}
        self.core='Core_04'
        if ceratotitan:
            self.name='Ceratotitan'
            self.actor='LivingCeratotitan'
            self.hull='scCeratotitan'
            self.sections=[self.hull]
            self.core='Core_03'
            self.height=3.5
            self.lift=4.8
            self.helm=.25
            self.port=8.6
            self.panels=[(2.8,-8,-3.5),(2.5,-3.5,-1),(1.1,-1,.9)]
            self.anchors={'Mount_LandingRamp':[-8.6,-2.25,0.],
                          'Mount_PilotSeat':[0.,.25,3.55],
                          'Mount_KittenPerch_Cockpit':[.75,.05,4.12],
                          'Mount_KittenPerch_01':[1.65,-2.5,4.12],
                          'Mount_KittenPerch_02':[-1.65,-4.2,4.12],
                          'Mount_KittenDock':[1.7,-3.1,3.55],
                          'Mount_CrewSeat_01':[-1.4,-2.6,3.55],
                          'Mount_Workbench_01':[-1.75,-6.6,3.5],
                          'Mount_Hatch_Main':[-1.3,-4.7,3.55]}
        if self.horn:
            self.name='HornScythe' if scythe else 'HornRam'
            self.actor='Living'+self.name
            self.hull='sc'+self.name
            self.sections=[self.hull]
            self.core='Core_03'
            self.lift=6.55 if scythe else 3.7
            self.height=5.35 if scythe else 2.3
            self.helm=-1.75 if scythe else 3.9
            self.port=9.6 if scythe else 7.
            self.center=-1.3 if scythe else 0.
            self.panels=([(.55,-2.95,-1.35)] if scythe else
                         [(2.8,-5.5,1.9),(1.5,1.9,3.35),(.9,3.35,4.4)])
            self.anchors={'Mount_LandingRamp':[-self.port,-2.55 if scythe else -1.65,0.],
                          'Mount_PilotSeat':[self.center,self.helm,self.height+.05],
                          'Mount_KittenPerch_Cockpit':[-.93,-1.8,6.] if scythe else [.65,3.78,2.95],
                          'Mount_Hatch_Main':[-1.3,-2.55,5.4] if scythe else [-1.45,-1.65,2.35],
                          'Mount_KittenPerch_01':[-.93,-2.45,6.] if scythe else [1.75,.5,2.95],
                          'Mount_KittenPerch_02':[-1.68,-2.,6.] if scythe else [-1.85,1.,2.95],
                          'Mount_KittenDock':[-.93,-2.65,5.4] if scythe else [1.75,1.,2.35]}
            if ram:
                self.anchors.update(Mount_CrewSeat_01=[-1.45,0.,2.35],Mount_Workbench_01=[-2.1,-4.,2.3])
        if manta:
            self.name='Manta'
            self.actor='LivingManta'
            self.hull='scSpaceManta'
            self.sections=[self.hull]
            self.core='Spine_01'
            self.lift=4.2
            self.height=5.35
            self.helm=7.55
            self.port=7.4
            self.panels=[(.70,5.9,8.1)]
            self.anchors={'Mount_PilotSeat':[0.,7.55,5.4],
                          'Mount_Hatch_Main':[0.,6.4,5.4],
                          'Mount_LandingRamp':[-7.4,6.4,0.],
                          'Mount_KittenPerch_Cockpit':[.47,7.55,6.],
                          'Mount_KittenPerch_01':[-.47,6.6,6.],
                          'Mount_KittenPerch_02':[.47,6.6,6.],
                          'Mount_KittenDock':[-.47,7.1,5.4]}
        if self.variant:
            self.name='Manta'+self.variant
            self.actor='Living'+self.name
            self.hull='scSpace'+self.name
            self.sections=[self.hull]
            self.core='Spine_01' if scout else 'Core_01'
            self.lift=3.65 if scout else 7.55 if guardian else 4.5
            self.height=1.8 if scout else 7.55 if guardian else 4.1
            self.helm=3.3 if scout else 8.15 if guardian else 5.95
            self.port=12. if scout else 15.
            if scout:
                self.panels=[(.65,1.65,3.85)]
            elif guardian:
                self.panels=[(2.8,-3.,2.4),(1.5,2.4,6.),(.8,6.,8.7)]
            else:
                self.panels=[(2.8,-3.,2.4),(1.3,2.4,4.8),(.7,4.8,6.45)]
            y=2.15 if scout else .15
            z=self.height+.05
            self.anchors={'Mount_PilotSeat':[0.,self.helm,z],
                          'Mount_Hatch_Main':[0. if scout else -1.4,y,z],
                          'Mount_LandingRamp':[-self.port,y,0.],
                          'Mount_KittenPerch_Cockpit':[.45,self.helm,z+.6],
                          'Mount_KittenPerch_01':[-.45,y+.2,z+.6],
                          'Mount_KittenPerch_02':[.45,y+.2,z+.6],
                          'Mount_KittenDock':[-.45,self.helm-.4,z]}
            if self.manta_crew:
                self.anchors.update(Mount_CrewSeat_01=[-1.4,1.55,z],Mount_Workbench_01=[-2.1,-1.75,self.height],
                                    Mount_KittenPerch_01=[-2.25,.35,z+.6],Mount_KittenPerch_02=[.9,3.,z+.6])
        self.offsets = {}
        rear = [0.,0.,0.]
        for section in self.sections:
            spec=self.spec(section)
            sockets={s['name']:s['pos'] for s in spec['sockets']}
            offset=[a-b for a,b in zip(rear,sockets.get('Link_Front',[0,0,0]))]
            self.offsets[section]=offset
            if 'Link_Rear' in sockets:
                rear=[a+b for a,b in zip(offset,sockets['Link_Rear'])]

    def folder(self, section):
        task = (4 if section==self.hull else 5) if self.whale or self.leviathan or self.ceratotitan or self.horn or self.manta else 3
        return OUTPUT / f'livingships_task{task}'

    def spec(self, section):
        return json.loads((self.folder(section)/(section+'.skeleton.json')).read_text())
