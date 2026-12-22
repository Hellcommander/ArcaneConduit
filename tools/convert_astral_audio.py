"""Render spatial mono PCM from the original Soulash 2 Astral Magic cues."""
from pathlib import Path
import sys
import numpy as np
import soundfile as sf

CUES = """astral_frostline astral_riftchain astral_collapse summon_astral_wisp_swarm
wisp_powered_swap astral_mantle astral_recrystallization astral_discharge
astral_frost_charge astral_crystal_cage astral_windstorm_barrier astral_wisp_ambush
astral_soul_rend astral_overdrawn corruption_burst rupture_spark_chain
shatterfrost_collapse astral_frost_aura stamina_burning_light_trigger""".split()

def render(source, dest):
    dest.mkdir(parents=True,exist_ok=True)
    for key in CUES:
        pcm, rate = sf.read(source/(key+".ogg"), always_2d=True)
        mono = pcm.mean(axis=1)
        peak = np.max(np.abs(mono))
        if not np.isfinite(peak) or peak<.001:
            raise ValueError(key)
        out = dest/("d2_asm_"+key+".wav")
        sf.write(out, mono*min(.85,.78/peak), rate, subtype="PCM_16")
        info = sf.info(out)
        assert info.channels==1 and info.frames==len(mono) and info.subtype=="PCM_16"
        print(key,rate,len(mono))

if __name__=="__main__":
    render(Path(sys.argv[1]),Path(sys.argv[2]))
