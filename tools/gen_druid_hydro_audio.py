"""Render original mono pressure jets, splash transients and water resonances."""
from pathlib import Path
import json
import sys
import wave
import numpy as np


def render(key, seed):
    rng = np.random.default_rng(1737+seed)
    heavy = key in {"WaterfallBlast","GreatDeluge","WhirlpoolBlast","SummonGreaterWaterElemental"}
    jet = key in {"WaterJet","HydraulicPressure","PressurizedCore"}
    sustain = 1.9 if heavy else .68 if jet else 1.2
    t = np.arange(int(48000*sustain))/48000
    noise = rng.normal(size=len(t))
    low = np.convolve(noise,np.ones(130)/np.sqrt(130),"same")
    water = np.convolve(noise,np.ones(11)/np.sqrt(11),"same")
    f = 59 if heavy else 160 if jet else 95+seed*2
    y = (.52*low+.22*water+(.3 if jet else .055)*noise)*np.exp(-t*3/sustain)
    y += .66*np.sin(2*np.pi*f*(t-.48*t*t))*np.exp(-9*t)
    for i in range(16 if jet else 58):
        x = np.maximum(t-rng.uniform(0,sustain*.75),0)
        pitch = rng.uniform(300,1600)
        y += .18*np.sin(2*np.pi*pitch*(x+3*x*x))*np.exp(-x*54)
    if heavy:
        y += .4*low*np.sin(np.pi*t/sustain)**2
    y *= np.clip(t/.004,0,1)*np.clip((sustain-t)/.12,0,1)
    return (np.tanh(y)*21000).astype("<i2").tobytes()


if __name__=="__main__":
    folder=Path(sys.argv[1])
    folder.mkdir(parents=True,exist_ok=True)
    source=Path(__file__).resolve().parents[1]/"spells/d2_elements.json"
    rows=json.loads(source.read_bytes())["presets"]
    keys=[r["pattern"] for r in rows.values() if r["source"]=="DruidHydromancy"]
    for i,key in enumerate(keys):
        clip=render(key.removeprefix("Hydro"),i)
        path=folder/("d2_hyd_"+key+".wav")
        with wave.open(str(path),"wb") as out:
            out.setparams((1,2,48000,0,"NONE",""))
            out.writeframes(clip)
        with wave.open(str(path),"rb") as check:
            assert check.readframes(check.getnframes())==clip
    print(len(keys),"pressure cues rendered and verified")
