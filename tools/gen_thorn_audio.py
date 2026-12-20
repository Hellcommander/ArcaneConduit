"""Generate Thornblight cues from resonant wood, rushing air and quill transients."""
from pathlib import Path
import json
import wave
import numpy as np

root=Path(__file__).resolve().parents[1]
cfg=json.loads((root/"MadScience/plugins/ArcaneConduit/Thornblight.json").read_bytes())
out=root.parent/"Build/HailPass/ThornInstall/Data/Sound/ArcaneConduit"
out.mkdir(parents=True,exist_ok=True)
names={row["sound"] for row in [cfg["shift"],*cfg["form"],*cfg["shared"]]}
names.add("d2_qr_spikecoat_attack_mono")
for i,key in enumerate(sorted(names)):
    rng=np.random.default_rng(700+i)
    growl=any(word in key for word in ("roar","neutral","thornbear","charge"))
    swarm=any(word in key for word in ("storm","burst","wall","ambush","nest"))
    t=np.arange(int(48000*(1.06 if growl else .58 if swarm else .29)))/48000
    air=rng.normal(size=len(t))
    wind=np.convolve(air,np.ones(64)/8,"same")
    if growl:
        phase=np.cumsum((65+7*i)*(1+.26*np.sin(6*t)+.04*wind))*2*np.pi/48000
        y=(np.tanh(2*np.sin(phase)+.4*np.sin(2.02*phase))+.36*wind)*(.8+.2*np.sin(92*t))
    else:
        y=wind*.09
        for j in range(11 if swarm else 3):
            x=np.maximum(0,t-j*(.033 if swarm else .009))
            p=rng.uniform(600,2400)
            y+=(np.sin(2*np.pi*p*x*np.exp(-5*x))+.43*air)*np.exp(-32*x)*np.minimum(1,1600*x)
    y*=np.minimum(1,t*220)*np.sin(np.pi*(.5+.5*t/t[-1]))**2
    with wave.open(str(out/(key+".wav")),"wb") as w:
        w.setparams((1,2,48000,len(t),"NONE",""))
        w.writeframes((y/max(abs(y))*18000).astype("<i2").tobytes())
print(len(names),"synthesized Thornblight cues")
