"""Render spatial, mono weather cues from oscillators and filtered noise."""
from pathlib import Path
import sys
import wave

import numpy as np

RATE = 48000


def render(key, seconds, seed):
    rng = np.random.default_rng(seed)
    t = np.arange(round(seconds * RATE)) / RATE
    tau = 2 * np.pi
    noise = rng.normal(size=len(t))

    def smooth(n):
        return np.convolve(noise, np.ones(n) / np.sqrt(n), "same")

    def ring(start, hz, decay, sweep=0):
        x = np.maximum(t - start, 0)
        return np.sin(tau * (hz*x + sweep*x*x/2)) * np.exp(-x/decay)

    if key == "diamonddust":
        y = .19 * (smooth(9)-.42*smooth(54)) * np.sin(np.pi*t/seconds)**2
        for i in range(28):
            start = rng.uniform(.01, 1.12)
            hz = rng.choice([880, 1320, 1760, 2217, 2640]) * rng.uniform(.987, 1.013)
            y += .42*ring(start,hz,.13) + .12*ring(start,hz*2.62,.055)
    elif key == "rod":
        y = .82*ring(0,164,.23,-105) + .55*ring(.003,933,.31)
        y += .28*ring(.009,2497,.16) + .49*noise*np.exp(-t/.024)
        y += .23*ring(.075,242,.19,1640) + .32*ring(.082,196,.27)
    elif key == "rainfront":
        y = .28*(smooth(5)+.65*smooth(75))*np.sin(np.pi*t/seconds)**.7
        for i in range(100):
            y += .3*ring(rng.uniform(0,seconds-.15),rng.uniform(650,2500),.012,16000)
    elif key == "freezingfog":
        y = .3*(smooth(34)+smooth(180))*np.sin(np.pi*t/seconds)**1.4
        for i in range(6):
            y += .14*ring(i*.21,782+i*7,.7,-145)
    elif key == "highsun":
        y = .24*smooth(90)*np.sin(np.pi*t/seconds)
        for i,f in enumerate([196,294,392,588,784,1176]):
            y += .21*ring(i*.071,f,.76,22)
    elif key == "flare":
        y = (.7*smooth(32)+.26*noise)*np.exp(-t/.38)
        y += ring(0,160,.22,-290)+.44*ring(.05,550,.35,1400)
    elif key == "freeze":
        y = .55*smooth(7)*np.exp(-t/.18)+ring(0,208,.19,-370)
        for i in range(18):
            y += .2*ring(rng.uniform(0,.32),rng.uniform(1200,5000),.15,-600)
    elif key == "stormcell":
        y = smooth(110)*.43*np.sin(np.pi*t/seconds)
        for delay in np.arange(.04, seconds-.1, .24):
            x = t-delay
            y += .62*(noise+smooth(6))*(x>=0)*np.exp(-np.maximum(x,0)/.033)
    elif key == "sundog":
        y = .22*ring(0,392,.74,38)
        for i in range(5):
            y += .14*ring(.32*i,784+196*(i%3),.24,540)
    elif key == "heatstroke":
        y = .38*(smooth(65)+.34*noise)*np.sin(np.pi*t/seconds)
        for delay in np.arange(.03, seconds-.2, .5):
            y += ring(delay,113,.081,-155)+.5*ring(delay+.13,78,.065,-80)
    elif key == "whiteout":
        y = (.54*smooth(91)+.23*smooth(7))*np.sin(np.pi*t/seconds)*(.78+.22*np.cos(9*t))
        for i in range(32):
            y += .14*ring(rng.uniform(0,seconds-.25),rng.uniform(1000,3600),.1,-650)
    elif key == "breaking":
        y = .48*smooth(260)*np.exp(-t/.72)
        for i,hz in enumerate([165,247,330,494,659,989]):
            y += .32*ring(.053*i,hz,.5,20)
    elif key == "weatherwise":
        y = .13*smooth(90)*np.sin(np.pi*t/seconds)
        for i,hz in enumerate([330,495,660,825,990]):
            y += .27*ring(.092*i,hz,.52,10)
    elif key == "eye":
        y = .32*smooth(65)*np.sin(np.pi*t/seconds)
        for i in range(6):
            x = t-.4*i
            y += .29*smooth([8,140,26][i%3])*(x>=0)*np.exp(-np.maximum(x,0)/.19)
            y += .28*ring(.4*i,[210,525,1050][i%3],.21,-125)
    elif key == "rainshadow":
        y = .16*(smooth(9)+smooth(110))*np.sin(np.pi*t/seconds)
        for i in range(65):
            y += .18*ring(rng.uniform(0,seconds-.15),rng.uniform(560,2100),.03,8000)
        y += .16*ring(.13,440,.74,9)
    elif key == "heart":
        y = .15*smooth(210)*np.sin(np.pi*t/seconds)
        for i in range(3):
            y += .78*ring(.65*i,102,.095,-185)+.42*ring(.65*i+.145,76,.10,-105)
            y += .23*ring(.65*i+.19,330+i*165,.39,55)
    else:
        y = .76*smooth(380)*np.exp(-t/.63) + .42*ring(.015,89,.43,-35)
        for delay, gain in [(0,1),(.047,.66),(.153,.45),(.31,.23)]:
            x = t-delay
            y += gain*(noise*.4+smooth(14))*(x>=0)*np.exp(-np.maximum(x,0)/.043)
    y *= np.clip(t/.003,0,1)*np.clip((seconds-t)/.13,0,1)
    y = np.tanh(y*.9)
    return (y * (22600 / np.max(np.abs(y)))).astype("<i2")


def main(folder):
    folder.mkdir(parents=True, exist_ok=True)
    for seed, (key, duration) in enumerate([("diamonddust",1.6),("rod",.94),("sheet",2.1),
            ("rainfront",2.5),("freezingfog",2.4),("highsun",1.9),("flare",1.1),("freeze",1.35),
            ("stormcell",1.8),("sundog",1.8),("heatstroke",2.1),("whiteout",2.8),("breaking",1.6),
            ("weatherwise",1.75),("eye",2.5),("rainshadow",2.2),("heart",2.25)]):
        samples = render(key, duration, 715+seed)
        path = folder / ("d2_wm_" + key + ".wav")
        with wave.open(str(path),"wb") as wav:
            wav.setparams((1,2,RATE,0,"NONE",""))
            wav.writeframes(samples.tobytes())
        with wave.open(str(path),"rb") as wav:
            assert wav.getparams()[:4] == (1,2,RATE,len(samples))
            assert wav.readframes(len(samples)) == samples.tobytes()
        print(path.name, len(samples), "frames")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
