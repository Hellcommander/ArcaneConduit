"""Synthesize wind cues from filtered noise, vortex rotation and pressure transients."""
import json
from pathlib import Path
import sys
import wave
import numpy as np

def render(key, seed):
    rng = np.random.default_rng(2921 + seed)
    storm = key in {"BaroSkyCollapse", "BaroTempest", "BaroHeartoftheGale", "BaroSummonStormElemental", "BaroUnleashMomentum", "BaroShearNova"}
    spiral = key in {"BaroMiniTornado", "BaroCycloneGrip", "BaroLivingGale", "BaroSummonAirElemental", "BaroInhale", "BaroUplift"}
    length = 2.4 if spiral else 1.5 if storm else .48 + (seed%7)*.08
    t = np.arange(int(48000*length))/48000
    x = t / length
    noise = rng.normal(size=t.size)
    def filtered(n):
        return np.convolve(noise,np.ones(n)/np.sqrt(n),"same")
    wind = .48*filtered(96)+.26*(filtered(16)-filtered(55))
    pitch = (245+(seed%11)*33)*(1.3-x) + 18*np.sin(31*t)
    tone = np.sin(2*np.pi*np.cumsum(pitch)/48000)
    y = (wind+.08*tone)*np.sin(np.pi*x)**2
    if spiral:
        y *= .68+.32*np.cos((13+seed)*t+5*t*t)
    if storm:
        a = np.maximum(0,t-length*.58)
        y += (filtered(270)+np.sin(330*a))*np.exp(-6*a)*np.minimum(1,120*a)
    y *= np.minimum(1,(length-t)*20)
    return (y*(24800/np.max(np.abs(y)))).astype("<i2").tobytes()

if __name__=="__main__":
    dest=Path(sys.argv[1])
    dest.mkdir(parents=True,exist_ok=True)
    data=json.loads((Path(__file__).resolve().parents[1]/"spells/d2_elements.json").read_bytes())
    keys=[r["pattern"] for r in data["presets"].values() if r["source"]=="DruidBaromancy"]
    for i,key in enumerate(keys):
        clip=render(key,i)
        path=dest/("d2_brm_"+key+".wav")
        with wave.open(str(path),"wb") as out:
            out.setparams((1,2,48000,0,"NONE",""))
            out.writeframes(clip)
        with wave.open(str(path),"rb") as check:
            assert check.readframes(check.getnframes())==clip
    print(len(keys),"wind cues verified")
